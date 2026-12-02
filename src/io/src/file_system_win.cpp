// SPDX-License-Identifier: Apache-2.0
//
// The real IFileSystem on Windows: wide Win32 APIs only, every path in the
// extended-length (\\?\) form so MAX_PATH never applies (see frost/io/path.hpp).

#include "frost/io/file_system.hpp"
#include "frost/io/os_error.hpp"
#include "frost/io/path.hpp"
#include "frost/io/utf.hpp"

#include "internal.hpp"
#include "random_access_reader.hpp"
#include "save_alias_journal_win.hpp"
#include "save_metadata_win.hpp"
#include "save_reservation_win.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <format>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include <windows.h>

#include <aclapi.h>

namespace frost::io {
namespace {

using detail::UniqueHandle;

constexpr DWORD kShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
// Largest single ReadFile/WriteFile request: 1 GiB keeps the DWORD byte count far from overflow.
constexpr std::size_t kMaxIoChunk = std::size_t{1} << 30;

// FILETIME counts 100 ns ticks since 1601-01-01; the system clock counts from 1970-01-01.
IClock::SystemTime toSystemTime(FILETIME time) noexcept {
    constexpr std::int64_t kTicksFrom1601To1970 = 116'444'736'000'000'000;
    // Nanoseconds in int64 cover 1678..2262; clamp ticks so earlier or later stamps saturate.
    constexpr std::int64_t kMaxTicks = std::numeric_limits<std::int64_t>::max() / 100;
    const std::uint64_t raw = (std::uint64_t{time.dwHighDateTime} << 32) | time.dwLowDateTime;
    std::int64_t ticks =
        static_cast<std::int64_t>(std::min<std::uint64_t>(raw, std::uint64_t{1} << 62)) - kTicksFrom1601To1970;
    ticks = std::clamp(ticks, -kMaxTicks, kMaxTicks);
    return IClock::SystemTime(std::chrono::nanoseconds(ticks * 100));
}

// GetFileAttributesW, or INVALID_FILE_ATTRIBUTES.
DWORD attributesOf(const std::wstring& widePath) noexcept { return GetFileAttributesW(widePath.c_str()); }

// `name` as UTF-8 with every unpaired surrogate replaced by U+FFFD (for messages only).
std::string lossyUtf8(std::wstring_view name) {
    std::wstring repaired(name);
    for (std::size_t i = 0; i < repaired.size(); ++i) {
        const wchar_t unit = repaired[i];
        const bool high = unit >= 0xD800 && unit <= 0xDBFF;
        const bool low = unit >= 0xDC00 && unit <= 0xDFFF;
        if (high && i + 1 < repaired.size() && repaired[i + 1] >= 0xDC00 && repaired[i + 1] <= 0xDFFF) {
            ++i; // A valid pair.
        } else if (high || low) {
            repaired[i] = 0xFFFD;
        }
    }
    return fromWide(repaired).value_or(std::string("?"));
}

// Whether the entry at `widePath` itself (a directory link included) has the directory attribute.
bool isDirectory(const std::wstring& widePath) noexcept {
    const DWORD attributes = attributesOf(widePath);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

/*
 * Whether `widePath` reaches a directory once symlinks and junctions are followed,
 * as status() decides it (and POSIX stat). A dangling link is not one: opening it
 * fails with a NotFound code. When the open fails for another reason (a sharing
 * violation, access denied), the entry's own directory attribute decides.
 */
bool reachesDirectory(const std::wstring& widePath) noexcept {
    const UniqueHandle handle(CreateFileW(widePath.c_str(), FILE_READ_ATTRIBUTES, kShareAll, nullptr, OPEN_EXISTING,
                                          FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    if (!handle.valid()) {
        return errorCodeFromWin32(GetLastError()) != ErrorCode::NotFound && isDirectory(widePath);
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (GetFileInformationByHandle(handle.get(), &info) == FALSE) {
        return isDirectory(widePath);
    }
    return (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

// Whether the entry at `widePath` is itself (not following it) a symbolic link or a junction,
// the reparse points listDirectory reports as FileType::Symlink. Other reparse points
// (OneDrive placeholders, deduplicated files) are ordinary files and directories.
bool isLink(const std::wstring& widePath) noexcept {
    const UniqueHandle handle(CreateFileW(widePath.c_str(), FILE_READ_ATTRIBUTES, kShareAll, nullptr, OPEN_EXISTING,
                                          FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!handle.valid()) {
        return false;
    }
    FILE_ATTRIBUTE_TAG_INFO info{};
    if (GetFileInformationByHandleEx(handle.get(), FileAttributeTagInfo, &info, sizeof(info)) == FALSE) {
        return false;
    }
    return (info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 &&
           (info.ReparseTag == IO_REPARSE_TAG_SYMLINK || info.ReparseTag == IO_REPARSE_TAG_MOUNT_POINT);
}

// A temp file created beside its target: its UTF-8 and Win32 spellings and the open handle.
struct TempFile {
    std::string path;
    std::wstring widePath;
    UniqueHandle handle;
};

// Protected DACL granting GENERIC_ALL exclusively to the current process's user SID.
class CurrentUserPrivateSecurity {
public:
    CurrentUserPrivateSecurity() = default;
    CurrentUserPrivateSecurity(const CurrentUserPrivateSecurity&) = delete;
    CurrentUserPrivateSecurity& operator=(const CurrentUserPrivateSecurity&) = delete;

    Result<void> initialize(std::string_view path) {
        HANDLE rawToken = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &rawToken))
            return std::unexpected(lastWin32Error("safeWrite: open process token for", path));
        const UniqueHandle token(rawToken);
        DWORD tokenSize = 0;
        GetTokenInformation(token.get(), TokenUser, nullptr, 0, &tokenSize);
        if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || tokenSize == 0)
            return std::unexpected(lastWin32Error("safeWrite: size process user SID for", path));
        m_tokenUser.resize(tokenSize);
        if (!GetTokenInformation(token.get(), TokenUser, m_tokenUser.data(), tokenSize, &tokenSize))
            return std::unexpected(lastWin32Error("safeWrite: read process user SID for", path));
        PSID userSid = reinterpret_cast<TOKEN_USER*>(m_tokenUser.data())->User.Sid;
        const DWORD aclSize =
            static_cast<DWORD>(sizeof(ACL) + sizeof(ACCESS_ALLOWED_ACE) - sizeof(DWORD) + GetLengthSid(userSid));
        m_acl.resize(aclSize);
        auto* acl = reinterpret_cast<PACL>(m_acl.data());
        if (!InitializeAcl(acl, aclSize, ACL_REVISION) ||
            !AddAccessAllowedAce(acl, ACL_REVISION, GENERIC_ALL, userSid) ||
            !InitializeSecurityDescriptor(&m_sd, SECURITY_DESCRIPTOR_REVISION) ||
            !SetSecurityDescriptorDacl(&m_sd, TRUE, acl, FALSE) ||
            !SetSecurityDescriptorControl(&m_sd, SE_DACL_PROTECTED, SE_DACL_PROTECTED)) {
            return std::unexpected(lastWin32Error("safeWrite: build private DACL for", path));
        }
        return {};
    }

    SECURITY_ATTRIBUTES attributes() noexcept {
        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.lpSecurityDescriptor = &m_sd;
        sa.bInheritHandle = FALSE;
        return sa;
    }

private:
    std::vector<unsigned char> m_tokenUser;
    std::vector<unsigned char> m_acl;
    SECURITY_DESCRIPTOR m_sd{};
};

/*
 * Creates writeFileAtomic's temp file for `name` in `directory` exclusively, for writing; a name
 * collision (a stale file from a killed process that reused our pid) moves on to the next id.
 * `operation` names the caller in the error ("writeFileAtomic: create temp file for").
 */
Result<TempFile> createTempFile(std::string_view directory, std::string_view name, std::string_view operation,
                                std::string_view path, SECURITY_ATTRIBUTES* security = nullptr,
                                DWORD desiredAccess = GENERIC_WRITE, DWORD shareMode = 0,
                                DWORD flagsAndAttributes = FILE_ATTRIBUTE_NORMAL) {
    TempFile temp;
    for (int attempt = 0; !temp.handle.valid(); ++attempt) {
        auto tempPath = joinPath(directory, detail::atomicTempName(name, detail::nextUniqueId()), PathStyle::Windows);
        if (!tempPath) {
            return std::unexpected(std::move(tempPath.error()));
        }
        auto wide = toWin32Path(*tempPath);
        if (!wide) {
            return std::unexpected(std::move(wide.error()));
        }
        temp.path = std::move(*tempPath);
        temp.widePath = std::move(*wide);
        temp.handle.reset(CreateFileW(temp.widePath.c_str(), desiredAccess, shareMode, security, CREATE_NEW,
                                      flagsAndAttributes, nullptr));
        if (!temp.handle.valid()) {
            const DWORD error = GetLastError();
            if (error != ERROR_FILE_EXISTS || attempt >= 16) {
                return std::unexpected(win32Error(error, operation, path));
            }
        }
    }
    return temp;
}

// Writes all of `data` at the file's current position. Returns ERROR_SUCCESS or the Win32 error.
DWORD writeAll(HANDLE file, std::string_view data) noexcept {
    for (std::size_t written = 0; written < data.size();) {
        const DWORD want = static_cast<DWORD>(std::min(data.size() - written, kMaxIoChunk));
        DWORD done = 0;
        if (WriteFile(file, data.data() + written, want, &done, nullptr) == FALSE) {
            return GetLastError();
        }
        written += done;
    }
    return ERROR_SUCCESS;
}

// ASCII-case-insensitive equality; the file system folds more than ASCII, but a final path that
// differs beyond ASCII case is treated as another spelling.
bool equalIgnoringAsciiCase(std::string_view a, std::string_view b) noexcept {
    return std::ranges::equal(a, b, [](char x, char y) {
        const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
        return lower(x) == lower(y);
    });
}

/*
 * The existing, normalised `normalized` with each component after the root in the name the
 * directory lists it under (real case, long name), links and subst drives kept as spelled; the
 * drive letter is upper-cased. One FindFirstFileExW per component. `path` names the call in errors.
 */
Result<std::string> realCaseOfComponents(const std::string& normalized, std::string_view path) {
    std::vector<std::string_view> names;
    std::string_view current = normalized;
    for (std::string_view parent = parentPath(current, PathStyle::Windows); !parent.empty();
         parent = parentPath(current, PathStyle::Windows)) {
        names.push_back(fileName(current, PathStyle::Windows));
        current = parent;
    }
    std::string out(current);
    if (out.size() >= 2 && out[1] == ':' && out[0] >= 'a' && out[0] <= 'z') {
        out[0] = static_cast<char>(out[0] - 'a' + 'A');
    }
    for (auto it = names.rbegin(); it != names.rend(); ++it) {
        auto candidate = joinPath(out, *it, PathStyle::Windows);
        if (!candidate) {
            return candidate;
        }
        auto wide = toWin32Path(*candidate);
        if (!wide) {
            return std::unexpected(std::move(wide.error()));
        }
        WIN32_FIND_DATAW data{};
        HANDLE find = FindFirstFileExW(wide->c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, 0);
        if (find == INVALID_HANDLE_VALUE) {
            return std::unexpected(lastWin32Error("canonicalPath", path));
        }
        FindClose(find);
        auto name = fromWide(data.cFileName);
        if (!name) {
            return std::unexpected(std::move(name.error()));
        }
        auto joined = joinPath(out, *name, PathStyle::Windows);
        if (!joined) {
            return joined;
        }
        out = std::move(*joined);
    }
    return out;
}

// safeWrite's retries of a replace that another program's open handle blocks (antivirus scanners
// and indexers hold files for milliseconds).
constexpr int kBusyRetries = 3;
constexpr DWORD kBusyRetryMs = 30;

// The attributes SetFileAttributesW accepts, for putting a read-only file's attributes back.
constexpr DWORD kSettableAttributes = FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM |
                                      FILE_ATTRIBUTE_ARCHIVE | FILE_ATTRIBUTE_NOT_CONTENT_INDEXED |
                                      FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_TEMPORARY;

/*
 * The normalised UTF-8 path GetFinalPathNameByHandleW reports for `handle`, with the \\?\ and
 * \\?\UNC\ prefixes turned back into "C:\..." and "\\server\share\...". `what` and `path` name the
 * operation in errors.
 */
Result<std::string> finalPathOfHandle(HANDLE handle, std::string_view what, std::string_view path) {
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length = GetFinalPathNameByHandleW(handle, buffer.data(), static_cast<DWORD>(buffer.size()),
                                                       FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
        if (length == 0) {
            return std::unexpected(lastWin32Error(what, path));
        }
        if (length < buffer.size()) {
            buffer.resize(length);
            break;
        }
        buffer.resize(length); // Too small: `length` includes the terminator.
    }
    std::wstring plain;
    if (std::wstring_view(buffer).starts_with(L"\\\\?\\UNC\\")) {
        plain = L"\\\\" + buffer.substr(8);
    } else if (std::wstring_view(buffer).starts_with(L"\\\\?\\")) {
        plain = buffer.substr(4);
    } else {
        plain = std::move(buffer);
    }
    auto utf8 = fromWide(plain);
    if (!utf8) {
        return std::unexpected(std::move(utf8.error()));
    }
    return normalizePath(*utf8, PathStyle::Windows);
}

/*
 * The normalised UTF-8 path of the file `widePath` finally names, all links followed
 * (GetFinalPathNameByHandleW). NotFound when the link dangles.
 */
Result<std::string> finalPathOf(const std::wstring& widePath, std::string_view path) {
    const UniqueHandle handle(CreateFileW(widePath.c_str(), FILE_READ_ATTRIBUTES, kShareAll, nullptr, OPEN_EXISTING,
                                          FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    if (!handle.valid()) {
        const DWORD error = GetLastError();
        if (errorCodeFromWin32(error) == ErrorCode::NotFound) {
            return fail(ErrorCode::NotFound,
                        std::format("safeWrite '{}': the symbolic link points at a file that does not exist", path));
        }
        return std::unexpected(win32Error(error, "safeWrite: resolve the link", path));
    }
    return finalPathOfHandle(handle.get(), "safeWrite: resolve the link", path);
}

/*
 * safeWrite for a file with one link: a flushed temp file beside it, swapped in with ReplaceFileW,
 * which carries the target's attributes, ACL, alternate streams, object id and creation time over
 * to it. Every failure leaves the target as it was and removes the temp file, except when
 * ReplaceFileW reports that it removed the target but could not rename the temp file
 * (ERROR_UNABLE_TO_MOVE_REPLACEMENT): then the temp file is moved into place, and kept if that
 * fails too, because it then holds the only copy.
 */
Result<void> replaceWithTemp(const std::string& target, const std::wstring& wideTarget, std::string_view data,
                             std::string_view path) {
    auto temp = createTempFile(parentPath(target, PathStyle::Windows), fileName(target, PathStyle::Windows),
                               "safeWrite: create temp file for", path);
    if (!temp) {
        return std::unexpected(std::move(temp.error()));
    }
    const auto abandon = [&](Error error) -> std::unexpected<Error> {
        temp->handle.reset();
        DeleteFileW(temp->widePath.c_str());
        return std::unexpected(std::move(error));
    };
    if (const DWORD error = writeAll(temp->handle.get(), data); error != ERROR_SUCCESS) {
        return abandon(win32Error(error, "safeWrite: write temp file for", path));
    }
    if (FlushFileBuffers(temp->handle.get()) == FALSE) {
        return abandon(lastWin32Error("safeWrite: flush temp file for", path));
    }
    if (CloseHandle(temp->handle.release()) == FALSE) {
        return abandon(lastWin32Error("safeWrite: close temp file for", path));
    }
    constexpr DWORD kMove = MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH;
    for (int attempt = 0;; ++attempt) {
        if (ReplaceFileW(wideTarget.c_str(), temp->widePath.c_str(), nullptr, 0, nullptr, nullptr) != FALSE) {
            return {};
        }
        const DWORD error = GetLastError();
        switch (error) {
        case ERROR_UNABLE_TO_MOVE_REPLACEMENT:
            if (MoveFileExW(temp->widePath.c_str(), wideTarget.c_str(), kMove) != FALSE) {
                return {};
            }
            return fail(ErrorCode::IoError,
                        std::format("safeWrite '{}': the old file was removed but the new content could not be "
                                    "moved into place; it is kept in '{}'",
                                    path, temp->path));
        case ERROR_INVALID_FUNCTION:
        case ERROR_NOT_SUPPORTED:
        case ERROR_CALL_NOT_IMPLEMENTED:
            // A file system without ReplaceFile support (some network redirectors): a plain rename.
            if (MoveFileExW(temp->widePath.c_str(), wideTarget.c_str(), kMove) != FALSE) {
                return {};
            }
            return abandon(lastWin32Error("safeWrite: replace", path));
        case ERROR_UNABLE_TO_REMOVE_REPLACED:
        case ERROR_SHARING_VIOLATION:
        case ERROR_LOCK_VIOLATION:
        case ERROR_USER_MAPPED_FILE:
            if (attempt < kBusyRetries) {
                Sleep(kBusyRetryMs);
                continue;
            }
            return abandon(
                Error(ErrorCode::Busy, std::format("safeWrite '{}': the file is in use by another program and was left "
                                                   "unchanged (Win32 error {})",
                                                   path, error)));
        default: return abandon(win32Error(error, "safeWrite: replace", path));
        }
    }
}

Result<std::vector<unsigned char>> capturedDacl(HANDLE file, std::string_view path) {
    DWORD size = 0;
    GetKernelObjectSecurity(file, DACL_SECURITY_INFORMATION, nullptr, 0, &size);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER)
        return std::unexpected(lastWin32Error("safeWrite: size security of", path));
    std::vector<unsigned char> security(size);
    if (!GetKernelObjectSecurity(file, DACL_SECURITY_INFORMATION, security.data(), size, &size))
        return std::unexpected(lastWin32Error("safeWrite: read security of", path));
    security.resize(size);
    return security;
}

Result<void> copyAlternateStreams(HANDLE original, const std::wstring& wideTarget, const std::wstring& wideTemp,
                                  SECURITY_ATTRIBUTES* security, std::string_view path) {
    std::vector<unsigned char> buffer(4096);
    for (;;) {
        if (GetFileInformationByHandleEx(original, FileStreamInfo, buffer.data(), static_cast<DWORD>(buffer.size())))
            break;
        const DWORD error = GetLastError();
        if (error == ERROR_MORE_DATA) {
            if (buffer.size() >= 16U * 1024U * 1024U)
                return fail(ErrorCode::OutOfRange, "safeWrite: alternate stream list exceeds 16 MiB");
            buffer.resize(buffer.size() * 2);
            continue;
        }
        if (error == ERROR_HANDLE_EOF || error == ERROR_INVALID_FUNCTION || error == ERROR_NOT_SUPPORTED)
            return {};
        return std::unexpected(win32Error(error, "safeWrite: enumerate alternate streams for", path));
    }

    std::size_t offset = 0;
    std::vector<char> chunk(64 * 1024);
    while (offset + offsetof(FILE_STREAM_INFO, StreamName) <= buffer.size()) {
        const auto* entry = reinterpret_cast<const FILE_STREAM_INFO*>(buffer.data() + offset);
        if (entry->StreamNameLength > buffer.size() - offset - offsetof(FILE_STREAM_INFO, StreamName))
            break;
        const std::wstring_view streamName(entry->StreamName, entry->StreamNameLength / sizeof(wchar_t));
        if (streamName != L"::$DATA" && streamName.size() > 6 && streamName.front() == L':' &&
            streamName.ends_with(L":$DATA")) {
            const std::wstring suffix(streamName.substr(0, streamName.size() - 6));
            const std::wstring srcStream = wideTarget + suffix;
            const std::wstring dstStream = wideTemp + suffix;
            const UniqueHandle src(CreateFileW(srcStream.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                                               nullptr, OPEN_EXISTING,
                                               FILE_FLAG_SEQUENTIAL_SCAN | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
            if (!src.valid())
                return std::unexpected(lastWin32Error("safeWrite: open alternate stream for", path));
            const UniqueHandle dst(CreateFileW(dstStream.c_str(), GENERIC_WRITE, kShareAll, security, CREATE_NEW,
                                               FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
            if (!dst.valid())
                return std::unexpected(lastWin32Error("safeWrite: create alternate stream for", path));
            for (;;) {
                DWORD got = 0;
                if (ReadFile(src.get(), chunk.data(), static_cast<DWORD>(chunk.size()), &got, nullptr) == FALSE)
                    return std::unexpected(lastWin32Error("safeWrite: read alternate stream for", path));
                if (got == 0)
                    break;
                if (const DWORD error = writeAll(dst.get(), std::string_view(chunk.data(), got));
                    error != ERROR_SUCCESS)
                    return std::unexpected(win32Error(error, "safeWrite: write alternate stream for", path));
            }
            if (FlushFileBuffers(dst.get()) == FALSE)
                return std::unexpected(lastWin32Error("safeWrite: flush alternate stream for", path));
        }
        if (entry->NextEntryOffset == 0)
            break;
        offset += entry->NextEntryOffset;
    }
    return {};
}

Result<void> setFileAttributesOnHandle(HANDLE handle, DWORD attributes, std::string_view operation,
                                       std::string_view path) {
    FILE_BASIC_INFO basic{};
    basic.FileAttributes = attributes != 0 ? attributes : FILE_ATTRIBUTE_NORMAL;
    if (!SetFileInformationByHandle(handle, FileBasicInfo, &basic, sizeof(basic)))
        return std::unexpected(lastWin32Error(operation, path));
    return {};
}

Result<void> setAttributesIfSameIdentity(const std::wstring& wideTarget, const detail::SaveFileIdentity& identity,
                                         DWORD attributes, std::string_view operation, std::string_view path) {
    const UniqueHandle handle(CreateFileW(wideTarget.c_str(), FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES, kShareAll,
                                          nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!handle.valid())
        return std::unexpected(lastWin32Error(operation, path));
    detail::SaveFileIdentity current{};
    if (!detail::saveFileIdentity(handle.get(), current) || !(current == identity))
        return fail(ErrorCode::Busy, std::format("safeWrite '{}': the target changed while saving", path));
    return setFileAttributesOnHandle(handle.get(), attributes, operation, path);
}

// Candidate local-NTFS save path: all metadata work is done on an owned temp created with a
// restrictive current-user DACL before a single same-volume handle rename. Unsupported identity
// metadata is refused before the target or any temp is changed.
Result<std::optional<Error>> replaceWithCopy(const std::string& target, const std::wstring& wideTarget,
                                             const detail::SaveFileIdentity& identity, std::string_view data,
                                             std::string_view path) {
    UniqueHandle original;
    for (int attempt = 0;; ++attempt) {
        original.reset(CreateFileW(wideTarget.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
                                   OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        if (original.valid())
            break;
        const DWORD error = GetLastError();
        const bool busy =
            error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION || error == ERROR_USER_MAPPED_FILE;
        if (busy && attempt < kBusyRetries) {
            Sleep(kBusyRetryMs);
            continue;
        }
        if (busy)
            return fail(ErrorCode::Busy,
                        std::format("safeWrite '{}': the file is in use and was left unchanged", path));
        return std::unexpected(win32Error(error, "safeWrite: open source", path));
    }
    detail::SaveFileIdentity opened{};
    if (!detail::saveFileIdentity(original.get(), opened) || !(opened == identity))
        return fail(ErrorCode::Busy, std::format("safeWrite '{}': the file changed while saving", path));
    save_metadata::Metadata metadata;
    if (const DWORD error = save_metadata::queryMetadata(original.get(), wideTarget, metadata); error != ERROR_SUCCESS)
        return std::unexpected(win32Error(error, "safeWrite: inspect metadata for", path));
    if (metadata.hasObjectId)
        return fail(ErrorCode::IoError,
                    std::format("safeWrite '{}': files with an NTFS object ID are not supported in "
                                "this beta; the file was left unchanged. Copy your edits to a new, unencrypted file",
                                path));

    BY_HANDLE_FILE_INFORMATION origInfo{};
    if (!GetFileInformationByHandle(original.get(), &origInfo))
        return std::unexpected(lastWin32Error("safeWrite: read attributes of", path));
    const DWORD attributes = origInfo.dwFileAttributes;
    if ((attributes & FILE_ATTRIBUTE_ENCRYPTED) != 0)
        return fail(ErrorCode::IoError,
                    std::format("safeWrite '{}': encrypted files are not supported in this beta; "
                                "the file was left unchanged. Copy your edits to a new, unencrypted file",
                                path));
    FILETIME creation{};
    if (!GetFileTime(original.get(), &creation, nullptr, nullptr))
        return std::unexpected(lastWin32Error("safeWrite: read creation time of", path));
    auto security = capturedDacl(original.get(), path);
    if (!security)
        return std::unexpected(std::move(security.error()));
    USHORT compression = COMPRESSION_FORMAT_NONE;
    DWORD compressionBytes = 0;
    if ((attributes & FILE_ATTRIBUTE_COMPRESSED) != 0 &&
        (!DeviceIoControl(original.get(), FSCTL_GET_COMPRESSION, nullptr, 0, &compression, sizeof(compression),
                          &compressionBytes, nullptr) ||
         compressionBytes != sizeof(compression)))
        return std::unexpected(lastWin32Error("safeWrite: read compression of", path));
    CurrentUserPrivateSecurity privateSecurity;
    if (auto secInit = privateSecurity.initialize(path); !secInit)
        return std::unexpected(std::move(secInit.error()));
    SECURITY_ATTRIBUTES tempSa = privateSecurity.attributes();
    auto temp = createTempFile(parentPath(target, PathStyle::Windows), fileName(target, PathStyle::Windows),
                               "safeWrite: create temp file for", path, &tempSa,
                               GENERIC_READ | GENERIC_WRITE | DELETE | WRITE_DAC, kShareAll,
                               FILE_ATTRIBUTE_NORMAL | FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT);
    if (!temp)
        return std::unexpected(std::move(temp.error()));
    const auto abandon = [&](Error error) -> std::unexpected<Error> {
        if (temp->handle.valid())
            static_cast<void>(setFileAttributesOnHandle(temp->handle.get(), FILE_ATTRIBUTE_NORMAL,
                                                        "safeWrite: clear temp attributes for", path));
        temp->handle.reset();
        DWORD cleanup = ERROR_SUCCESS;
        if (!DeleteFileW(temp->widePath.c_str())) {
            cleanup = GetLastError();
            if (cleanup == ERROR_FILE_NOT_FOUND)
                cleanup = ERROR_SUCCESS;
        }
        if (cleanup != ERROR_SUCCESS)
            return fail(ErrorCode::IoError, std::format("{}; private temp '{}' was retained (Win32 error {})",
                                                        error.describe(), temp->path, cleanup));
        return std::unexpected(std::move(error));
    };
    PSID originalOwner = nullptr, originalGroup = nullptr, copiedOwner = nullptr, copiedGroup = nullptr;
    PSECURITY_DESCRIPTOR originalDescriptor = nullptr, copiedDescriptor = nullptr;
    const DWORD oldSecurity =
        GetSecurityInfo(original.get(), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION,
                        &originalOwner, &originalGroup, nullptr, nullptr, &originalDescriptor);
    const DWORD newSecurity =
        GetSecurityInfo(temp->handle.get(), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION,
                        &copiedOwner, &copiedGroup, nullptr, nullptr, &copiedDescriptor);
    const bool sameOwner = oldSecurity == ERROR_SUCCESS && newSecurity == ERROR_SUCCESS &&
                           EqualSid(originalOwner, copiedOwner) && EqualSid(originalGroup, copiedGroup);
    if (originalDescriptor)
        LocalFree(originalDescriptor);
    if (copiedDescriptor)
        LocalFree(copiedDescriptor);
    if (!sameOwner)
        return abandon(Error(
            ErrorCode::IoError,
            std::format("safeWrite '{}': owner or group cannot be preserved; the file was left unchanged", path)));
    if ((attributes & FILE_ATTRIBUTE_COMPRESSED) != 0) {
        DWORD returned = 0;
        if (!DeviceIoControl(temp->handle.get(), FSCTL_SET_COMPRESSION, &compression, sizeof(compression), nullptr, 0,
                             &returned, nullptr))
            return abandon(lastWin32Error("safeWrite: preserve compression for", path));
    }
    if (auto streams = copyAlternateStreams(original.get(), wideTarget, temp->widePath, &tempSa, path); !streams)
        return abandon(std::move(streams.error()));
    if (const DWORD error = writeAll(temp->handle.get(), data); error != ERROR_SUCCESS)
        return abandon(win32Error(error, "safeWrite: write copied temp for", path));
    if (!SetFileTime(temp->handle.get(), &creation, nullptr, nullptr))
        return abandon(lastWin32Error("safeWrite: preserve creation time for", path));
    auto observedDacl = capturedDacl(temp->handle.get(), path);
    if (!observedDacl)
        return abandon(std::move(observedDacl.error()));
    if (*observedDacl != *security) {
        std::vector<unsigned char> restoreBuffer = *security;
        auto* restoreDescriptor = reinterpret_cast<PSECURITY_DESCRIPTOR>(restoreBuffer.data());
        SECURITY_DESCRIPTOR_CONTROL control{};
        DWORD revision = 0;
        if (!GetSecurityDescriptorControl(restoreDescriptor, &control, &revision))
            return abandon(lastWin32Error("safeWrite: inspect DACL for", path));
        // On Windows, SetKernelObjectSecurity strips SE_DACL_AUTO_INHERITED unless
        // SE_DACL_AUTO_INHERIT_REQ is also set on the input descriptor.
        if ((control & SE_DACL_AUTO_INHERITED) != 0 &&
            !SetSecurityDescriptorControl(restoreDescriptor, SE_DACL_AUTO_INHERIT_REQ, SE_DACL_AUTO_INHERIT_REQ)) {
            return abandon(lastWin32Error("safeWrite: prepare DACL control flags for", path));
        }
        // Restore the exact captured self-relative DACL descriptor directly via the kernel object
        // API so inherited ACEs and control bits are preserved verbatim without re-merging parent
        // inheritance over already-inherited entries.
        if (!SetKernelObjectSecurity(temp->handle.get(), DACL_SECURITY_INFORMATION, restoreDescriptor))
            return abandon(lastWin32Error("safeWrite: preserve DACL for", path));
        observedDacl = capturedDacl(temp->handle.get(), path);
        if (!observedDacl)
            return abandon(std::move(observedDacl.error()));
        if (*observedDacl != *security)
            return abandon(
                Error(ErrorCode::IoError,
                      std::format("safeWrite '{}': DACL cannot be preserved; the file was left unchanged", path)));
    }
    const DWORD copiedAttributes = attributes & kSettableAttributes;
    if (auto attrsSet =
            setFileAttributesOnHandle(temp->handle.get(), copiedAttributes, "safeWrite: preserve attributes for", path);
        !attrsSet)
        return abandon(std::move(attrsSet.error()));
    if (!FlushFileBuffers(temp->handle.get()))
        return abandon(lastWin32Error("safeWrite: flush copied temp for", path));
    detail::SaveFileIdentity current{};
    UniqueHandle named(CreateFileW(wideTarget.c_str(), FILE_READ_ATTRIBUTES, kShareAll, nullptr, OPEN_EXISTING,
                                   FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!named.valid() || !detail::saveFileIdentity(named.get(), current) || !(current == identity))
        return abandon(Error(ErrorCode::Busy, std::format("safeWrite '{}': target changed while saving", path)));
    const std::wstring journalPath = detail::aliasJournalPath(wideTarget);
    if (journalPath.empty())
        return abandon(Error(ErrorCode::IoError, "safeWrite: cannot name alias recovery record"));
    detail::SaveFileIdentity prepared{};
    if (!detail::saveFileIdentity(temp->handle.get(), prepared))
        return abandon(lastWin32Error("safeWrite: identify copied temp for", path));
    detail::SaveFileReservation preparedReservation(prepared);
    if (!preparedReservation.valid())
        return abandon(win32Error(preparedReservation.error(), "safeWrite: reserve copied temp for", path));
    if (!metadata.shortName.empty()) {
        detail::AliasRecord record;
        record.target = wideTarget;
        record.temp = temp->widePath;
        record.alias = metadata.shortName;
        record.header.original = identity;
        record.header.prepared = prepared;
        if (const DWORD error = detail::writeAliasRecord(journalPath, record); error != ERROR_SUCCESS)
            return abandon(
                Error(ErrorCode::IoError,
                      std::format("safeWrite '{}': cannot create alias recovery record '{}' (Win32 error {})", path,
                                  lossyUtf8(journalPath), error)));
    }
    if (const DWORD error = detail::publishCopy(temp->handle.get(), wideTarget); error != ERROR_SUCCESS)
        return abandon(win32Error(error, "safeWrite: publish copied temp for", path));
    if (!metadata.shortName.empty()) {
        if (const DWORD error = save_metadata::restoreShortName(temp->handle.get(), metadata.shortName);
            error != ERROR_SUCCESS)
            return std::optional<Error>{Error(
                ErrorCode::IoError,
                std::format("'{}' was saved, but its short name needs recovery (Win32 error {}); record '{}' retained",
                            path, error, lossyUtf8(journalPath)))};
        if (!DeleteFileW(journalPath.c_str()))
            return std::optional<Error>{Error(
                ErrorCode::IoError,
                std::format("'{}' was saved, but alias recovery record '{}' could not be removed (Win32 error {})",
                            path, lossyUtf8(journalPath), GetLastError()))};
    }
    return std::optional<Error>{};
}

/*
 * safeWrite for a file with several hard links: rewritten in place through one handle that denies
 * other writers. A larger content first extends the file (the space is allocated then, so a full
 * disk fails before any byte changes); then the bytes are written from the start, the end is set
 * and the file flushed.
 */
Result<void> rewriteInPlace(const std::wstring& wideTarget, const detail::SaveFileIdentity& identity,
                            std::string_view data, std::string_view path) {
    const UniqueHandle file(CreateFileW(wideTarget.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!file.valid()) {
        return std::unexpected(lastWin32Error("safeWrite: open the hard-linked file", path));
    }
    BY_HANDLE_FILE_INFORMATION openedInfo{};
    if (GetFileType(file.get()) != FILE_TYPE_DISK || !GetFileInformationByHandle(file.get(), &openedInfo) ||
        (openedInfo.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) != 0) {
        return fail(ErrorCode::Busy, std::format("safeWrite '{}': the target is no longer a regular file", path));
    }
    detail::SaveFileIdentity opened{};
    if (!detail::saveFileIdentity(file.get(), opened) || !(opened == identity)) {
        return fail(ErrorCode::Busy, std::format("safeWrite '{}': the file changed while saving", path));
    }
    LARGE_INTEGER size{};
    if (GetFileSizeEx(file.get(), &size) == FALSE) {
        return std::unexpected(lastWin32Error("safeWrite: size of", path));
    }
    FILE_END_OF_FILE_INFO end{};
    end.EndOfFile.QuadPart = static_cast<LONGLONG>(data.size());
    if (static_cast<std::uint64_t>(size.QuadPart) < data.size() &&
        SetFileInformationByHandle(file.get(), FileEndOfFileInfo, &end, sizeof(end)) == FALSE) {
        return std::unexpected(lastWin32Error("safeWrite: reserve space for", path));
    }
    if (const DWORD error = writeAll(file.get(), data); error != ERROR_SUCCESS) {
        return std::unexpected(win32Error(error, "safeWrite: rewrite (the file may be incomplete)", path));
    }
    if (SetFileInformationByHandle(file.get(), FileEndOfFileInfo, &end, sizeof(end)) == FALSE) {
        return std::unexpected(lastWin32Error("safeWrite: set the end of", path));
    }
    if (FlushFileBuffers(file.get()) == FALSE) {
        return std::unexpected(lastWin32Error("safeWrite: flush", path));
    }
    return {};
}

// Outcome of creating one directory, for createDirectories' walk.
enum class MkdirOutcome : unsigned char { Done, ParentMissing, Failed };

class WindowsFileSystem final : public IFileSystem {
public:
    constexpr WindowsFileSystem() noexcept = default;
    RandomAccessOpener randomAccessOpener() const override { return detail::openNativeRandomAccess; }

    Result<std::string> readFile(std::string_view path) override {
        auto wide = toWin32Path(path);
        if (!wide) {
            return std::unexpected(std::move(wide.error()));
        }
        UniqueHandle file(CreateFileW(wide->c_str(), GENERIC_READ, kShareAll, nullptr, OPEN_EXISTING,
                                      FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
        if (!file.valid()) {
            const DWORD error = GetLastError();
            if (error == ERROR_ACCESS_DENIED && isDirectory(*wide)) {
                return std::unexpected(detail::isADirectoryError("readFile", path));
            }
            return std::unexpected(win32Error(error, "readFile", path));
        }
        // Pipes and character devices (reachable through explicit \\?\ paths) never end.
        if (GetFileType(file.get()) != FILE_TYPE_DISK) {
            return fail(ErrorCode::InvalidArgument, "readFile '" + std::string(path) + "': not a regular file");
        }
        LARGE_INTEGER size{};
        if (GetFileSizeEx(file.get(), &size) == FALSE) {
            return std::unexpected(lastWin32Error("readFile", path));
        }
        // One spare byte lets the final zero-byte read land without reallocating; a file
        // that grows meanwhile is read to its new end.
        std::string out;
        out.resize(static_cast<std::size_t>(size.QuadPart) + 1);
        std::size_t used = 0;
        for (;;) {
            if (used == out.size()) {
                out.resize(out.size() + 64 * 1024);
            }
            const DWORD want = static_cast<DWORD>(std::min(out.size() - used, kMaxIoChunk));
            DWORD got = 0;
            if (ReadFile(file.get(), out.data() + used, want, &got, nullptr) == FALSE) {
                return std::unexpected(lastWin32Error("readFile", path));
            }
            if (got == 0) {
                break;
            }
            used += got;
        }
        out.resize(used);
        return out;
    }

    Result<std::string> readFileSnapshot(std::string_view path, std::size_t maxBytes) override {
        return readStableSnapshot(path, maxBytes, {});
    }

    static Result<std::string> readStableSnapshot(std::string_view path, std::size_t maxBytes,
                                                  std::string_view systemRecorder) {
        auto wide = toWin32Path(path);
        if (!wide)
            return std::unexpected(wide.error());
        UniqueHandle file(CreateFileW(wide->c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                      FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
        if (!file.valid())
            return std::unexpected(lastWin32Error("readFileSnapshot", path));
        BY_HANDLE_FILE_INFORMATION before{};
        if (GetFileType(file.get()) != FILE_TYPE_DISK || !GetFileInformationByHandle(file.get(), &before))
            return fail(ErrorCode::InvalidArgument, "snapshot is not a regular disk file");
        if (before.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY) ||
            (systemRecorder.empty() && before.nNumberOfLinks != 1))
            return fail(ErrorCode::PermissionDenied, "snapshot cannot follow links or reparse points");
        if (!systemRecorder.empty()) {
            const auto physical = finalPathOfHandle(file.get(), "readWindowsSystemRecorderSnapshot", path);
            if (!physical)
                return std::unexpected(physical.error());
            if (!equalIgnoringAsciiCase(*physical, systemRecorder))
                return fail(ErrorCode::PermissionDenied, "Windows recorder must be the physical System32 image");
        }
        const std::uint64_t size = (std::uint64_t(before.nFileSizeHigh) << 32) | before.nFileSizeLow;
        if (size > maxBytes)
            return fail(ErrorCode::OutOfRange, "snapshot exceeds its byte limit");
        std::string bytes(static_cast<std::size_t>(size), '\0');
        std::size_t used = 0;
        while (used < bytes.size()) {
            const DWORD wanted = static_cast<DWORD>(std::min<std::size_t>(bytes.size() - used, 64 * 1024));
            DWORD got = 0;
            if (!ReadFile(file.get(), bytes.data() + used, wanted, &got, nullptr))
                return std::unexpected(lastWin32Error("readFileSnapshot", path));
            if (got == 0)
                return fail(ErrorCode::Busy, "snapshot was truncated during its read");
            used += got;
        }
        char extra = 0;
        DWORD got = 0;
        if (!ReadFile(file.get(), &extra, 1, &got, nullptr))
            return std::unexpected(lastWin32Error("readFileSnapshot", path));
        BY_HANDLE_FILE_INFORMATION after{};
        if (!GetFileInformationByHandle(file.get(), &after))
            return std::unexpected(lastWin32Error("readFileSnapshot", path));
        if (got != 0 || after.dwVolumeSerialNumber != before.dwVolumeSerialNumber ||
            after.nFileIndexHigh != before.nFileIndexHigh || after.nFileIndexLow != before.nFileIndexLow ||
            after.nFileSizeHigh != before.nFileSizeHigh || after.nFileSizeLow != before.nFileSizeLow ||
            after.ftLastWriteTime.dwHighDateTime != before.ftLastWriteTime.dwHighDateTime ||
            after.ftLastWriteTime.dwLowDateTime != before.ftLastWriteTime.dwLowDateTime ||
            after.dwFileAttributes != before.dwFileAttributes || after.nNumberOfLinks != before.nNumberOfLinks)
            return fail(ErrorCode::Busy, "snapshot changed during its read");
        return bytes;
    }

    Result<void> writeFileAtomic(std::string_view path, std::string_view data) override {
        return writeFileAtomicImpl(path, data, std::nullopt);
    }

    Result<void> writeFileAtomicWithMtime(std::string_view path, std::string_view data,
                                          std::filesystem::file_time_type mtime) override {
        return writeFileAtomicImpl(path, data, mtime);
    }

    Result<void> writeFileAtomicImpl(std::string_view path, std::string_view data,
                                     std::optional<std::filesystem::file_time_type> mtime) {
        auto target = normalizePath(path, PathStyle::Windows);
        if (!target) {
            return std::unexpected(std::move(target.error()));
        }
        const std::string_view directory = parentPath(*target, PathStyle::Windows);
        const std::string_view name = fileName(*target, PathStyle::Windows);
        if (directory.empty() || name.empty()) {
            return fail(ErrorCode::InvalidArgument, "writeFileAtomic '" + std::string(path) + "': not a file path");
        }
        auto wideTarget = toWin32Path(*target);
        if (!wideTarget) {
            return std::unexpected(std::move(wideTarget.error()));
        }

        auto temp = createTempFile(directory, name, "writeFileAtomic: create temp file for", path);
        if (!temp) {
            return std::unexpected(std::move(temp.error()));
        }
        const std::wstring& wideTemp = temp->widePath;
        UniqueHandle& file = temp->handle;

        // From here on every failure removes the temp file.
        const auto abandon = [&](Error error) -> std::unexpected<Error> {
            file.reset();
            DeleteFileW(wideTemp.c_str());
            return std::unexpected(std::move(error));
        };
        if (const DWORD error = writeAll(file.get(), data); error != ERROR_SUCCESS) {
            return abandon(win32Error(error, "writeFileAtomic: write temp file for", path));
        }
        if (mtime) {
            static_assert(std::is_same_v<std::filesystem::file_time_type::period, std::ratio<1, 10000000>>,
                          "Windows file_clock must use 100 ns FILETIME ticks");
            const auto ticks = mtime->time_since_epoch().count();
            if (ticks < 0)
                return abandon(
                    Error(ErrorCode::InvalidArgument, "writeFileAtomic: timestamp predates Windows FILETIME epoch"));
            const auto raw = static_cast<std::uint64_t>(ticks);
            FILETIME ft{};
            ft.dwLowDateTime = static_cast<DWORD>(raw & 0xFFFFFFFFULL);
            ft.dwHighDateTime = static_cast<DWORD>(raw >> 32);
            if (SetFileTime(file.get(), nullptr, nullptr, &ft) == FALSE)
                return abandon(lastWin32Error("writeFileAtomic: set temporary file time for", path));
        }
        if (FlushFileBuffers(file.get()) == FALSE) {
            return abandon(lastWin32Error("writeFileAtomic: flush temp file for", path));
        }
        if (CloseHandle(file.release()) == FALSE) {
            return abandon(lastWin32Error("writeFileAtomic: close temp file for", path));
        }
        // Naming a backup makes both exceptional ReplaceFileW recovery locations explicit.
        const DWORD targetAttributes = mtime ? GetFileAttributesW(wideTarget->c_str()) : INVALID_FILE_ATTRIBUTES;
        const bool useBackup = mtime && targetAttributes != INVALID_FILE_ATTRIBUTES;
        const std::string backupPath = temp->path + ".backup";
        auto wideBackup = toWin32Path(backupPath);
        if (!wideBackup)
            return abandon(std::move(wideBackup.error()));
        for (int attempt = 0;; ++attempt) {
            const BOOL replaced = useBackup ? ReplaceFileW(wideTarget->c_str(), wideTemp.c_str(), wideBackup->c_str(),
                                                           0, nullptr, nullptr)
                                            : MoveFileExW(wideTemp.c_str(), wideTarget->c_str(),
                                                          MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
            if (replaced != FALSE)
                break;
            const DWORD error = GetLastError();
            if (useBackup) {
                if (auto recovery = detail::timestampedReplaceRecovery(error, *target, temp->path, backupPath))
                    return std::unexpected(std::move(*recovery)); // Keep both recovery files.
            }
            if (error == ERROR_ACCESS_DENIED && isDirectory(*wideTarget))
                return abandon(detail::isADirectoryError("writeFileAtomic", path));
            const DWORD attrs = attributesOf(*wideTarget);
            const bool transientAccessDenied = !useBackup && error == ERROR_ACCESS_DENIED &&
                                               attrs != INVALID_FILE_ATTRIBUTES &&
                                               (attrs & FILE_ATTRIBUTE_READONLY) == 0;
            const bool transientBusy = error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION ||
                                       error == ERROR_USER_MAPPED_FILE ||
                                       (useBackup && error == ERROR_UNABLE_TO_REMOVE_REPLACED) || transientAccessDenied;
            if (transientBusy && attempt < kBusyRetries) {
                Sleep(kBusyRetryMs);
                continue;
            }
            return abandon(win32Error(error, "writeFileAtomic: replace", path));
        }
        if (useBackup && DeleteFileW(wideBackup->c_str()) == FALSE)
            return fail(ErrorCode::IoError,
                        std::format("Atomic replacement succeeded, but its original backup remains at '{}': {}",
                                    backupPath, GetLastError()));
        return {};
    }

    Result<SafeWriteResult> safeWrite(std::string_view path, std::string_view data,
                                      const SafeWriteOptions& options) override {
        auto normalized = normalizePath(path, PathStyle::Windows);
        if (!normalized) {
            return std::unexpected(std::move(normalized.error()));
        }
        auto wide = toWin32Path(*normalized);
        if (!wide) {
            return std::unexpected(std::move(wide.error()));
        }
        SafeWriteResult result{std::move(*normalized), SafeWriteMethod::Replaced};
        std::wstring wideTarget = std::move(*wide);
        // A symlink stays a link: the file it names is written, in its own directory.
        if (isLink(wideTarget)) {
            auto resolved = finalPathOf(wideTarget, path);
            if (!resolved) {
                return std::unexpected(std::move(resolved.error()));
            }
            auto wideResolved = toWin32Path(*resolved);
            if (!wideResolved) {
                return std::unexpected(std::move(wideResolved.error()));
            }
            result.target = std::move(*resolved);
            wideTarget = std::move(*wideResolved);
        }
        std::string canonicalTarget = result.target;
        // One spelling and one path lock across aliases through junctions/symlinks.
        if (auto canonical = finalPathOf(wideTarget, path)) {
            canonicalTarget = *canonical;
            auto converted = toWin32Path(*canonical);
            if (!converted)
                return std::unexpected(std::move(converted.error()));
            wideTarget = std::move(*converted);
        } else if (canonical.error().code() != ErrorCode::NotFound) {
            return std::unexpected(std::move(canonical.error()));
        }
        detail::SavePathReservation pathReservation(wideTarget);
        if (!pathReservation.valid())
            return std::unexpected(win32Error(pathReservation.error(), "safeWrite: reserve path", path));
        UniqueHandle probe(CreateFileW(wideTarget.c_str(), FILE_READ_ATTRIBUTES, kShareAll, nullptr, OPEN_EXISTING,
                                       FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        if (!probe.valid()) {
            const DWORD error = GetLastError();
            if (errorCodeFromWin32(error) != ErrorCode::NotFound) {
                return std::unexpected(win32Error(error, "safeWrite", path));
            }
            // A missing target with an alias journal is ambiguous, never a new file.
            const std::wstring aliasJournal = detail::aliasJournalPath(wideTarget);
            if (aliasJournal.empty())
                return fail(ErrorCode::IoError, "safeWrite: cannot name alias recovery record");
            if (GetFileAttributesW(aliasJournal.c_str()) != INVALID_FILE_ATTRIBUTES)
                return fail(ErrorCode::IoError,
                            std::format("safeWrite '{}': alias recovery record '{}' needs attention", path,
                                        lossyUtf8(aliasJournal)));
            const DWORD markerError = GetLastError();
            if (markerError != ERROR_FILE_NOT_FOUND && markerError != ERROR_PATH_NOT_FOUND)
                return std::unexpected(win32Error(markerError, "safeWrite: inspect alias recovery record for", path));
            // The missing name may be an old short alias whose long-name file
            // was published immediately before a crash. Never create a split file.
            auto parent = toWin32Path(parentPath(result.target, PathStyle::Windows));
            if (!parent)
                return std::unexpected(std::move(parent.error()));
            if (auto canonicalParent = finalPathOf(*parent, path)) {
                auto parentWide = toWin32Path(*canonicalParent);
                if (!parentWide)
                    return std::unexpected(std::move(parentWide.error()));
                const auto slash = wideTarget.find_last_of(L"\\/");
                if (slash == std::wstring::npos)
                    return fail(ErrorCode::IoError, "safeWrite: cannot inspect missing name");
                std::wstring conflict;
                const DWORD scan = detail::findMissingAliasRecord(
                    *parentWide, std::wstring_view(wideTarget).substr(slash + 1), conflict);
                if (scan != ERROR_SUCCESS)
                    return std::unexpected(win32Error(scan, "safeWrite: inspect alias recovery records for", path));
                if (!conflict.empty())
                    return fail(
                        ErrorCode::IoError,
                        std::format("safeWrite '{}': this name needs alias recovery from '{}' before creating a file",
                                    path, lossyUtf8(conflict)));
            } else if (canonicalParent.error().code() != ErrorCode::NotFound) {
                return std::unexpected(std::move(canonicalParent.error()));
            }
            // A new file (a missing parent directory fails in writeFileAtomic with NotFound).
            if (auto written = writeFileAtomic(result.target, data); !written) {
                return std::unexpected(std::move(written.error()));
            }
            result.method = SafeWriteMethod::Created;
            return result;
        }
        BY_HANDLE_FILE_INFORMATION info{};
        if (GetFileInformationByHandle(probe.get(), &info) == FALSE) {
            return std::unexpected(lastWin32Error("safeWrite", path));
        }
        detail::SaveFileIdentity identity{info.dwVolumeSerialNumber, info.nFileIndexHigh, info.nFileIndexLow};
        detail::SaveFileReservation fileReservation(identity);
        if (!fileReservation.valid())
            return std::unexpected(win32Error(fileReservation.error(), "safeWrite: reserve file", path));
        UniqueHandle current(CreateFileW(wideTarget.c_str(), FILE_READ_ATTRIBUTES, kShareAll, nullptr, OPEN_EXISTING,
                                         FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        detail::SaveFileIdentity currentIdentity{};
        if (!current.valid() || !detail::saveFileIdentity(current.get(), currentIdentity) ||
            !(currentIdentity == identity))
            return fail(ErrorCode::Busy, std::format("safeWrite '{}': the target changed while saving", path));
        if (const DWORD recovery = detail::recoverAliasRecord(wideTarget, identity); recovery != ERROR_SUCCESS)
            return fail(ErrorCode::IoError,
                        std::format("safeWrite '{}': alias recovery record '{}' needs attention (Win32 error {})", path,
                                    lossyUtf8(detail::aliasJournalPath(wideTarget)), recovery));
        if (!GetFileInformationByHandle(current.get(), &info))
            return std::unexpected(lastWin32Error("safeWrite: refresh file identity", path));
        probe.reset();
        if ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            return std::unexpected(detail::isADirectoryError("safeWrite", path));
        }
        const bool linked = info.nNumberOfLinks > 1;
        bool localNtfs = false;
        {
            wchar_t volumeRoot[MAX_PATH]{}, filesystem[64]{};
            if (!GetVolumePathNameW(wideTarget.c_str(), volumeRoot, MAX_PATH) ||
                !GetVolumeInformationByHandleW(current.get(), nullptr, 0, nullptr, nullptr, nullptr, filesystem, 64))
                return std::unexpected(lastWin32Error("safeWrite: identify target filesystem for", path));
            const UINT driveType = GetDriveTypeW(volumeRoot);
            if (driveType == DRIVE_UNKNOWN || driveType == DRIVE_NO_ROOT_DIR)
                return fail(ErrorCode::IoError, std::format("safeWrite '{}': cannot identify target drive", path));
            localNtfs = driveType == DRIVE_FIXED && _wcsicmp(filesystem, L"NTFS") == 0;
        }
        bool hasObjectId = false;
        const bool encrypted = (info.dwFileAttributes & FILE_ATTRIBUTE_ENCRYPTED) != 0;
        if (localNtfs) {
            save_metadata::Metadata metadata;
            if (const DWORD error = save_metadata::queryMetadata(current.get(), wideTarget, metadata);
                error != ERROR_SUCCESS)
                return std::unexpected(win32Error(error, "safeWrite: inspect metadata for", path));
            hasObjectId = metadata.hasObjectId;
        }
        const DWORD attributes = info.dwFileAttributes & kSettableAttributes;
        const bool readOnly = (attributes & FILE_ATTRIBUTE_READONLY) != 0;
        if (readOnly) {
            if (!options.overwriteReadOnly) {
                return fail(ErrorCode::PermissionDenied,
                            std::format("safeWrite '{}': the file is read-only and was left unchanged", path));
            }
            const DWORD writable = attributes & ~DWORD{FILE_ATTRIBUTE_READONLY};
            if (auto cleared = setAttributesIfSameIdentity(wideTarget, identity, writable,
                                                           "safeWrite: clear the read-only attribute of", path);
                !cleared) {
                return std::unexpected(std::move(cleared.error()));
            }
        }
        const bool inPlace = linked || hasObjectId || encrypted;
        Result<void> written;
        if (inPlace)
            written = rewriteInPlace(wideTarget, identity, data, path);
        else if (localNtfs) {
            auto copied = replaceWithCopy(canonicalTarget, wideTarget, identity, data, path);
            if (!copied)
                written = std::unexpected(std::move(copied.error()));
            else
                result.warning = std::move(*copied);
        } else
            written = replaceWithTemp(result.target, wideTarget, data, path);
        if (!written) {
            if (readOnly) {
                static_cast<void>(setAttributesIfSameIdentity(wideTarget, identity, attributes,
                                                              "safeWrite: restore the read-only attribute of",
                                                              path)); // Best effort: as it was.
            }
            return std::unexpected(std::move(written.error()));
        }
        result.method = inPlace ? SafeWriteMethod::InPlace : SafeWriteMethod::Replaced;
        return result;
    }

    Result<FileStatus> status(std::string_view path) override {
        auto wide = toWin32Path(path);
        if (!wide) {
            return std::unexpected(std::move(wide.error()));
        }
        // Opening the path (rather than GetFileAttributesExW) follows symlinks and junctions;
        // FILE_FLAG_BACKUP_SEMANTICS is required to open directories.
        UniqueHandle handle(CreateFileW(wide->c_str(), FILE_READ_ATTRIBUTES, kShareAll, nullptr, OPEN_EXISTING,
                                        FILE_FLAG_BACKUP_SEMANTICS, nullptr));
        if (!handle.valid()) {
            const DWORD error = GetLastError();
            if (error != ERROR_SHARING_VIOLATION) {
                return std::unexpected(win32Error(error, "status", path));
            }
            // A few system files (pagefile.sys) refuse even attribute-only opens; their
            // directory entry still answers, though without following links.
            WIN32_FILE_ATTRIBUTE_DATA data{};
            if (GetFileAttributesExW(wide->c_str(), GetFileExInfoStandard, &data) == FALSE) {
                return std::unexpected(lastWin32Error("status", path));
            }
            const bool directory = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            return FileStatus{directory ? FileType::Directory : FileType::Regular,
                              directory ? 0 : (std::uint64_t{data.nFileSizeHigh} << 32) | data.nFileSizeLow,
                              toSystemTime(data.ftLastWriteTime)};
        }
        BY_HANDLE_FILE_INFORMATION info{};
        if (GetFileInformationByHandle(handle.get(), &info) == FALSE) {
            return std::unexpected(lastWin32Error("status", path));
        }
        FileStatus result;
        if ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            result.type = FileType::Directory;
        } else {
            result.type = GetFileType(handle.get()) == FILE_TYPE_DISK ? FileType::Regular : FileType::Other;
            result.size = (std::uint64_t{info.nFileSizeHigh} << 32) | info.nFileSizeLow;
        }
        result.mtime = toSystemTime(info.ftLastWriteTime);
        return result;
    }

    Result<std::vector<DirEntry>> listDirectory(std::string_view path) override { return list(path, nullptr); }

    Result<DirListing> listDirectoryWithDiagnostics(std::string_view path) override {
        DirListing listing;
        auto entries = list(path, &listing.issues);
        if (!entries) {
            return std::unexpected(std::move(entries.error()));
        }
        listing.entries = std::move(*entries);
        std::ranges::sort(listing.issues, {}, &DirListingIssue::name);
        return listing;
    }

    // The body of both listings; names that are not valid UTF-16 go to `issues` when given.
    Result<std::vector<DirEntry>> list(std::string_view path, std::vector<DirListingIssue>* issues) {
        auto wide = toWin32Path(path);
        if (!wide) {
            return std::unexpected(std::move(wide.error()));
        }
        std::wstring pattern = *wide;
        if (pattern.back() != L'\\') {
            pattern += L'\\';
        }
        pattern += L'*';
        WIN32_FIND_DATAW data{};
        HANDLE raw = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr,
                                      FIND_FIRST_EX_LARGE_FETCH);
        std::vector<DirEntry> entries;
        if (raw == INVALID_HANDLE_VALUE) {
            const DWORD error = GetLastError();
            const DWORD attributes = attributesOf(*wide);
            if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
                return std::unexpected(detail::notADirectoryError("listDirectory", path));
            }
            if (error == ERROR_FILE_NOT_FOUND && attributes != INVALID_FILE_ATTRIBUTES) {
                return entries; // An empty volume root has no "." or "..".
            }
            return std::unexpected(win32Error(error, "listDirectory", path));
        }
        // FindClose, not CloseHandle, releases a find handle.
        struct FindGuard {
            HANDLE handle;
            ~FindGuard() { FindClose(handle); }
        } guard{raw};
        do {
            const std::wstring_view name(data.cFileName);
            if (name == L"." || name == L"..") {
                continue;
            }
            auto utf8 = fromWide(name);
            if (!utf8) {
                // Not representable as UTF-8 (lone surrogate); see file_system.hpp.
                if (issues != nullptr) {
                    std::string lossy = lossyUtf8(name);
                    std::string message = std::format(
                        "listDirectory '{}': the name '{}' is not valid UTF-16 and was skipped", path, lossy);
                    issues->push_back(DirListingIssue{std::move(lossy), false,
                                                      Error(ErrorCode::InvalidArgument, std::move(message))});
                }
                continue;
            }
            FileType type = FileType::Regular;
            const DWORD attributes = data.dwFileAttributes;
            const bool link =
                (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 &&
                (data.dwReserved0 == IO_REPARSE_TAG_SYMLINK || data.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT);
            if (link) {
                type = FileType::Symlink;
            } else if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                type = FileType::Directory;
            } else if ((attributes & FILE_ATTRIBUTE_DEVICE) != 0) {
                type = FileType::Other;
            }
            entries.push_back(DirEntry{std::move(*utf8), type});
        } while (FindNextFileW(raw, &data) != FALSE);
        if (const DWORD error = GetLastError(); error != ERROR_NO_MORE_FILES) {
            return std::unexpected(win32Error(error, "listDirectory", path));
        }
        std::ranges::sort(entries, {}, &DirEntry::name);
        return entries;
    }

    Result<void> createDirectories(std::string_view path) override {
        auto normalized = normalizePath(path, PathStyle::Windows);
        if (!normalized) {
            return std::unexpected(std::move(normalized.error()));
        }
        // Walk up until a directory can be created or exists, then create the rest downwards.
        std::vector<std::string_view> missing;
        std::string_view current = *normalized;
        for (;;) {
            Error error(ErrorCode::Unknown);
            const MkdirOutcome outcome = makeDirectory(current, path, error);
            if (outcome == MkdirOutcome::Done) {
                break;
            }
            if (outcome == MkdirOutcome::Failed) {
                return std::unexpected(std::move(error));
            }
            missing.push_back(current);
            current = parentPath(current, PathStyle::Windows);
            if (current.empty()) {
                return fail(ErrorCode::NotFound,
                            "createDirectories '" + std::string(path) + "': the root does not exist");
            }
        }
        while (!missing.empty()) {
            // ParentMissing here means the parent just made (or found) is gone again; the error names it.
            const std::string_view child = missing.back();
            Error error(ErrorCode::NotFound, "createDirectories '" + std::string(path) + "': '" +
                                                 std::string(parentPath(child, PathStyle::Windows)) +
                                                 "' vanished before '" + std::string(child) + "' was created");
            if (makeDirectory(missing.back(), path, error) != MkdirOutcome::Done) {
                return std::unexpected(std::move(error));
            }
            missing.pop_back();
        }
        return {};
    }

    Result<void> removeFile(std::string_view path) override {
        auto wide = toWin32Path(path);
        if (!wide) {
            return std::unexpected(std::move(wide.error()));
        }
        if (DeleteFileW(wide->c_str()) == FALSE) {
            const DWORD error = GetLastError();
            if (error == ERROR_ACCESS_DENIED && isLink(*wide)) {
                // A directory symlink or junction: RemoveDirectoryW removes the link itself,
                // never the target or its contents, which is what POSIX unlink does.
                if (RemoveDirectoryW(wide->c_str()) == FALSE) {
                    return std::unexpected(lastWin32Error("removeFile", path));
                }
                return {};
            }
            if (error == ERROR_ACCESS_DENIED && isDirectory(*wide)) {
                return std::unexpected(detail::isADirectoryError("removeFile", path));
            }
            return std::unexpected(win32Error(error, "removeFile", path));
        }
        return {};
    }

    Result<void> removeDirectory(std::string_view path) override {
        auto wide = toWin32Path(path);
        if (!wide) {
            return std::unexpected(std::move(wide.error()));
        }
        // A link is removed with removeFile, as on POSIX (where rmdir on a symlink fails).
        if (isLink(*wide)) {
            return std::unexpected(detail::notADirectoryError("removeDirectory", path));
        }
        if (RemoveDirectoryW(wide->c_str()) == FALSE) {
            const DWORD error = GetLastError();
            if (error == ERROR_DIRECTORY) {
                return std::unexpected(detail::notADirectoryError("removeDirectory", path));
            }
            return std::unexpected(win32Error(error, "removeDirectory", path));
        }
        return {};
    }

    Result<void> rename(std::string_view from, std::string_view to) override {
        auto wideFrom = toWin32Path(from);
        if (!wideFrom) {
            return std::unexpected(std::move(wideFrom.error()));
        }
        auto wideTo = toWin32Path(to);
        if (!wideTo) {
            return std::unexpected(std::move(wideTo.error()));
        }
        if (MoveFileExW(wideFrom->c_str(), wideTo->c_str(), MOVEFILE_COPY_ALLOWED) == FALSE) {
            return std::unexpected(lastWin32Error("rename", from));
        }
        return {};
    }

    Result<std::string> physicalPath(std::string_view path) override {
        auto normalized = normalizePath(path, PathStyle::Windows);
        if (!normalized)
            return std::unexpected(normalized.error());
        auto wide = toWin32Path(*normalized);
        if (!wide)
            return std::unexpected(wide.error());
        // Follow the final reparse point as well as every parent; canonicalPath deliberately
        // opens the link itself to preserve document spelling and must remain separate.
        const UniqueHandle handle(
            CreateFileW(wide->c_str(), 0, kShareAll, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
        if (!handle.valid())
            return std::unexpected(lastWin32Error("physicalPath", path));
        return finalPathOfHandle(handle.get(), "physicalPath", path);
    }

    /*
     * One spelling per file (ADR 0042, ADR 0044): the real case of every component. The fast path
     * is GetFinalPathNameByHandleW, used when its answer differs from the normalised input in ASCII
     * case alone. Otherwise the path goes through a link, a junction, a subst drive or an 8.3 name,
     * which the final path would resolve: each component then takes its own real (long) name from
     * FindFirstFileExW, so the document stays where the user opened it.
     */
    Result<std::string> canonicalPath(std::string_view path) override {
        auto normalized = normalizePath(path, PathStyle::Windows);
        if (!normalized) {
            return normalized;
        }
        auto wide = toWin32Path(*normalized);
        if (!wide) {
            return std::unexpected(std::move(wide.error()));
        }
        // The name needs no access rights; FILE_FLAG_OPEN_REPARSE_POINT keeps a link as the link
        // (its own real-case name), FILE_FLAG_BACKUP_SEMANTICS opens directories.
        const UniqueHandle handle(CreateFileW(wide->c_str(), 0, kShareAll, nullptr, OPEN_EXISTING,
                                              FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        if (!handle.valid()) {
            return std::unexpected(lastWin32Error("canonicalPath", path));
        }
        auto final = finalPathOfHandle(handle.get(), "canonicalPath", path);
        if (!final) {
            return final;
        }
        if (final->size() == normalized->size() && equalIgnoringAsciiCase(*final, *normalized)) {
            return final;
        }
        return realCaseOfComponents(*normalized, path);
    }

    Result<bool> exists(std::string_view path) override {
        auto result = status(path);
        if (result) {
            return true;
        }
        if (result.error().code() == ErrorCode::NotFound) {
            return false;
        }
        return std::unexpected(std::move(result.error()));
    }

private:
    // Creates one directory. Done if it was created or already is a directory;
    // ParentMissing if its parent does not exist; otherwise Failed with `error` set.
    static MkdirOutcome makeDirectory(std::string_view normalized, std::string_view original, Error& error) {
        auto wide = toWin32Path(normalized);
        if (!wide) {
            error = std::move(wide.error());
            return MkdirOutcome::Failed;
        }
        if (CreateDirectoryW(wide->c_str(), nullptr) != FALSE) {
            return MkdirOutcome::Done;
        }
        const DWORD code = GetLastError();
        if (code == ERROR_PATH_NOT_FOUND) {
            return MkdirOutcome::ParentMissing;
        }
        // Volume roots answer ERROR_ACCESS_DENIED rather than ERROR_ALREADY_EXISTS. An existing
        // entry counts as a directory only if links lead to one, so a dangling junction fails
        // here, where it sits, as a dangling symlink does on POSIX.
        if (attributesOf(*wide) != INVALID_FILE_ATTRIBUTES) {
            if (reachesDirectory(*wide)) {
                return MkdirOutcome::Done;
            }
            error = Error(ErrorCode::AlreadyExists, "createDirectories '" + std::string(original) + "': '" +
                                                        std::string(normalized) + "' exists and is not a directory");
            return MkdirOutcome::Failed;
        }
        error = win32Error(code, "createDirectories", original);
        return MkdirOutcome::Failed;
    }
};

// constinit and trivially destructible: no code runs before main or after exit.
constinit WindowsFileSystem g_realFileSystem;

} // namespace

IFileSystem& realFileSystem() noexcept { return g_realFileSystem; }

Result<std::string> readWindowsSystemRecorderSnapshot(std::string_view path, std::size_t maxBytes) {
    wchar_t directory[MAX_PATH];
    const UINT length = GetSystemDirectoryW(directory, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return fail(ErrorCode::IoError, "GetSystemDirectoryW failed for the Windows recorder");
    const auto utf8 = fromWide(std::wstring_view(directory, length));
    if (!utf8)
        return std::unexpected(utf8.error());
    const auto required = joinPath(*utf8, "wpr.exe", PathStyle::Windows);
    const auto normalized = normalizePath(path, PathStyle::Windows);
    if (!required || !normalized || !equalIgnoringAsciiCase(*normalized, *required))
        return fail(ErrorCode::PermissionDenied, "Windows recorder must be requested through its System32 path");
    return WindowsFileSystem::readStableSnapshot(*required, maxBytes, *required);
}

} // namespace frost::io
