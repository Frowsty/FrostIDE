// SPDX-License-Identifier: Apache-2.0
//
// CMK-4 (cmake_compile_database.hpp): compile commands synthesized from the File API codemodel,
// fragment splitting, and the targets that list a file.

#include "frost/project/cmake_compile_database.hpp"

#include "frost/io/path.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace frost::project {

namespace {

constexpr char lowerAscii(char c) noexcept { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

std::string lowered(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(), lowerAscii);
    return out;
}

bool equalsIgnoringCase(std::string_view a, std::string_view b) noexcept {
    return std::ranges::equal(a, b, [](char x, char y) { return lowerAscii(x) == lowerAscii(y); });
}

std::string normalizedOrSelf(std::string_view path) {
    auto normalized = io::normalizePath(path);
    return normalized ? std::move(*normalized) : std::string(path);
}

// Whether a model path (already normalised) names `normalized`; ASCII case ignored on Windows.
bool samePath(std::string_view modelPath, std::string_view normalized) noexcept {
    if constexpr (io::kNativePathStyle == io::PathStyle::Windows)
        return equalsIgnoringCase(modelPath, normalized);
    else
        return modelPath == normalized;
}

bool isCLanguage(std::string_view language) noexcept {
    return language == "C" || language == "CXX" || language == "CUDA" || language == "OBJC" || language == "OBJCXX";
}

bool isCxxLanguage(std::string_view language) noexcept {
    return language == "CXX" || language == "OBJCXX" || language == "CUDA";
}

std::string_view headerLanguageFlag(std::string_view language) noexcept {
    if (language == "CXX")
        return "c++-header";
    if (language == "OBJC")
        return "objective-c-header";
    if (language == "OBJCXX")
        return "objective-c++-header";
    if (language == "CUDA")
        return "cuda";
    return "c-header";
}

std::string msCompatibilityVersion(std::string_view compilerVersion) {
    const std::size_t firstDot = compilerVersion.find('.');
    if (firstDot == std::string_view::npos || firstDot == 0)
        return {};
    const std::string_view major = compilerVersion.substr(0, firstDot);
    const std::string_view rest = compilerVersion.substr(firstDot + 1);
    const std::size_t secondDot = rest.find('.');
    const std::string_view minor = rest.substr(0, secondDot);
    if (minor.empty())
        return {};
    auto isDigits = [](std::string_view s) {
        return !s.empty() && std::ranges::all_of(s, [](char c) { return c >= '0' && c <= '9'; });
    };
    if (!isDigits(major) || !isDigits(minor))
        return {};
    return std::string(major) + "." + std::string(minor);
}

bool isTruthyCacheValue(std::string_view value) noexcept {
    return equalsIgnoringCase(value, "ON") || equalsIgnoringCase(value, "TRUE") || equalsIgnoringCase(value, "YES") ||
           value == "1";
}

bool gnuExtensionsEnabled(const CMakeProject& project, const CMakeCompileGroup& group) {
    if (group.languageExtensions.has_value())
        return *group.languageExtensions;
    const std::string key = "CMAKE_" + group.language + "_EXTENSIONS";
    if (const auto value = project.cacheValue(key))
        return isTruthyCacheValue(*value);
    return false;
}

// Dotted version `a` >= `b` ("19.44.35229.0" >= "19.29.30036.3"); missing parts count as 0.
bool versionAtLeast(std::string_view a, std::string_view b) {
    // The next dotted part's leading number (0 when it has none); consumes the part and its dot.
    const auto next = [](std::string_view& text) {
        const std::size_t dot = text.find('.');
        const std::string_view part = text.substr(0, dot);
        text = dot == std::string_view::npos ? std::string_view() : text.substr(dot + 1);
        unsigned long value = 0;
        (void)std::from_chars(part.data(), part.data() + part.size(), value);
        return value;
    };
    while (!a.empty() || !b.empty()) {
        const unsigned long x = next(a);
        const unsigned long y = next(b);
        if (x != y)
            return x > y;
    }
    return true;
}

// The compiler of `language`: the toolchains object's, else the cache's CMAKE_<LANG>_COMPILER.
std::optional<CMakeToolchain> compilerFor(const CMakeProject& project, std::string_view language) {
    for (const CMakeToolchain& toolchain : project.toolchains) {
        if (toolchain.language == language && !toolchain.compilerPath.empty())
            return toolchain;
    }
    const std::string name = "CMAKE_" + std::string(language) + "_COMPILER";
    if (auto path = project.cacheValue(name); path && !path->empty()) {
        CMakeToolchain toolchain;
        toolchain.language = std::string(language);
        toolchain.compilerPath = *path;
        if (auto id = project.cacheValue(name + "_ID"))
            toolchain.compilerId = *id;
        return toolchain;
    }
    return std::nullopt;
}

std::string withSeparator(std::string_view path, char separator) {
    std::string out(path);
    std::ranges::replace(out, separator == '\\' ? '/' : '\\', separator);
    return out;
}

// The build directory as the generators write a database's "directory": CMake's own spelling,
// with '/' separators (clangd passes it on as -fdebug-compilation-dir, so the spelling counts).
std::string workingDirectory(const CMakeProject& project) { return withSeparator(project.buildDirectory, '/'); }

// The command of `file` compiled with `group` (header comment); `header` forces the language.
std::optional<std::vector<std::string>> commandFor(const CMakeProject& project, const CMakeCompileGroup& group,
                                                   std::string_view file, bool header,
                                                   const CMakeCommandOptions& options) {
    const auto toolchain = compilerFor(project, group.language);
    if (!toolchain)
        return std::nullopt;
    const CMakeCompilerFrontend frontend = cmakeCompilerFrontend(*toolchain);
    const bool cxx = isCxxLanguage(group.language);
    const bool cuda = group.language == "CUDA";
    std::vector<std::string> args;
    args.push_back(toolchain->compilerPath);
    if (frontend == CMakeCompilerFrontend::Msvc) {
        args.emplace_back("/nologo");
        if (cxx && !cuda)
            args.emplace_back("/TP");
        else if (header && !cuda)
            args.emplace_back("/TC");
    } else if (frontend == CMakeCompilerFrontend::ClangCl) {
        args.emplace_back("/nologo");
        if (cxx && !cuda)
            args.emplace_back("-TP");
        else if (header && !cuda)
            args.emplace_back("-TC");
    }
    std::vector<std::string> fragmentArgs;
    bool hasStandardFlag = false;
    bool hasTargetFlag = false;
    bool hasSysrootFlag = false;
    bool hasMsCompatFlag = false;
    for (const std::string& fragment : group.flags) {
        for (std::string& argument : splitCompileCommandFragment(fragment, options.shell)) {
            if (argument.starts_with("-std=") || argument.starts_with("-std:") || argument.starts_with("/std:")) {
                hasStandardFlag = true;
            }
            if (argument == "--target" || argument == "-target" || argument.starts_with("--target=") ||
                argument.starts_with("-target=")) {
                hasTargetFlag = true;
            }
            if (argument == "--sysroot" || argument == "-isysroot" || argument.starts_with("--sysroot=") ||
                argument.starts_with("-isysroot")) {
                hasSysrootFlag = true;
            }
            if (argument.starts_with("-fms-compatibility-version") || argument.starts_with("-fmsc-version")) {
                hasMsCompatFlag = true;
            }
            fragmentArgs.push_back(std::move(argument));
        }
    }
    if (!hasTargetFlag && !toolchain->target.empty()) {
        args.push_back("--target=" + toolchain->target);
    }
    if (!hasSysrootFlag && !group.sysroot.empty()) {
        const std::string sysrootPath = withSeparator(group.sysroot, options.separator);
        const auto systemName = project.cacheValue("CMAKE_SYSTEM_NAME");
        if (frontend == CMakeCompilerFrontend::Gnu && systemName && equalsIgnoringCase(*systemName, "Darwin")) {
            args.emplace_back("-isysroot");
            args.push_back(sysrootPath);
        } else {
            args.push_back("--sysroot=" + sysrootPath);
        }
    }
    const bool emitToolchainMetadata =
        project.generator != "Ninja" || !toolchain->target.empty() || !group.sysroot.empty();
    if (frontend == CMakeCompilerFrontend::Msvc && !hasMsCompatFlag && emitToolchainMetadata &&
        (project.multiConfig || !toolchain->implicitIncludeDirectories.empty() || !toolchain->target.empty())) {
        if (const std::string compat = msCompatibilityVersion(toolchain->compilerVersion); !compat.empty()) {
            args.push_back("-fms-compatibility-version=" + compat);
        }
    }
    for (const std::string& define : group.defines)
        args.push_back("-D" + define);
    // Multi-config generators define the configuration being built (cmake-generators(7)).
    if (project.multiConfig && !project.configuration.empty())
        args.push_back("-DCMAKE_INTDIR=\"" + project.configuration + "\"");
    const bool external =
        frontend == CMakeCompilerFrontend::Msvc &&
        versionAtLeast(toolchain->compilerVersion.empty() ? "0" : toolchain->compilerVersion, "19.29.30036.3");
    bool anySystem = false;
    std::vector<std::string> seenIncludes;
    for (const CMakeIncludeDirectory& include : group.includeDirectories) {
        const std::string path = withSeparator(include.path, options.separator);
        seenIncludes.push_back(normalizedOrSelf(include.path));
        if (!include.system) {
            args.push_back("-I" + path);
            continue;
        }
        anySystem = true;
        switch (frontend) {
        case CMakeCompilerFrontend::Msvc: args.push_back((external ? "-external:I" : "-I") + path); break;
        case CMakeCompilerFrontend::ClangCl: args.push_back("-imsvc" + path); break;
        case CMakeCompilerFrontend::Gnu:
            args.emplace_back("-isystem");
            args.push_back(path);
            break;
        }
    }
    if (anySystem && external)
        args.emplace_back("-external:W0");
    if (emitToolchainMetadata && !toolchain->implicitIncludeDirectories.empty()) {
        for (const std::string& implicitDir : toolchain->implicitIncludeDirectories) {
            if (implicitDir.empty())
                continue;
            const std::string norm = normalizedOrSelf(implicitDir);
            if (std::ranges::any_of(seenIncludes, [&](const std::string& s) { return samePath(s, norm); }))
                continue;
            seenIncludes.push_back(norm);
            const std::string path = withSeparator(implicitDir, options.separator);
            if (frontend == CMakeCompilerFrontend::Msvc || frontend == CMakeCompilerFrontend::ClangCl) {
                args.push_back("/imsvc" + path);
            } else {
                args.emplace_back("-isystem");
                args.push_back(path);
            }
        }
    }
    for (std::string& argument : fragmentArgs) {
        args.push_back(std::move(argument));
    }
    if (!hasStandardFlag && !group.languageStandard.empty()) {
        const std::string& stdVal = group.languageStandard;
        if (frontend == CMakeCompilerFrontend::Msvc || frontend == CMakeCompilerFrontend::ClangCl) {
            if (cxx) {
                if (stdVal == "14")
                    args.emplace_back("/std:c++14");
                else if (stdVal == "17")
                    args.emplace_back("/std:c++17");
                else if (stdVal == "20")
                    args.emplace_back("/std:c++20");
                else if (stdVal == "23" || stdVal == "26")
                    args.emplace_back("/std:c++latest");
            } else {
                if (stdVal == "11")
                    args.emplace_back("/std:c11");
                else if (stdVal == "17")
                    args.emplace_back("/std:c17");
                else if (stdVal == "23")
                    args.emplace_back("/std:clatest");
            }
        } else {
            const bool gnuExt = !cuda && gnuExtensionsEnabled(project, group);
            const std::string_view prefix =
                cxx ? (gnuExt ? "-std=gnu++" : "-std=c++") : (gnuExt ? "-std=gnu" : "-std=c");
            args.push_back(std::string(prefix) + stdVal);
        }
    }
    if (header && frontend == CMakeCompilerFrontend::Gnu) {
        args.emplace_back("-x");
        args.emplace_back(headerLanguageFlag(group.language));
    }
    args.emplace_back("-c");
    if (frontend == CMakeCompilerFrontend::ClangCl)
        args.emplace_back("--");
    args.emplace_back(file);
    return args;
}

} // namespace

CMakeCompilerFrontend cmakeCompilerFrontend(const CMakeToolchain& toolchain) noexcept {
    if (toolchain.compilerId == "MSVC")
        return CMakeCompilerFrontend::Msvc;
    // The last component after either separator: a reply's compiler path is that of the machine that
    // configured it, so a Windows path is read on Linux too (and fileName needs a native absolute path).
    std::string_view path = toolchain.compilerPath;
    if (const std::size_t slash = path.find_last_of("/\\"); slash != std::string_view::npos)
        path.remove_prefix(slash + 1);
    std::string name = lowered(path);
    if (name.ends_with(".exe"))
        name.resize(name.size() - 4);
    if (name == "clang-cl" || name == "icx-cl" || name.ends_with("-clang-cl"))
        return CMakeCompilerFrontend::ClangCl;
    if (toolchain.compilerId.empty() && name == "cl")
        return CMakeCompilerFrontend::Msvc;
    return CMakeCompilerFrontend::Gnu;
}

CMakeShell nativeCMakeShell() noexcept {
    return io::kNativePathStyle == io::PathStyle::Windows ? CMakeShell::Windows : CMakeShell::Posix;
}

namespace {
Result<std::vector<std::string>> splitCompileCommand(std::string_view fragment, CMakeShell shell, bool strict) {
    const auto unsupported = [] {
        return fail(ErrorCode::Unsupported, "Compilation command contains shell syntax or incomplete quoting");
    };
    if (strict && fragment.find_first_of(std::string_view("\r\n\0", 3)) != fragment.npos)
        return unsupported();
    std::vector<std::string> words;
    std::string word;
    bool inWord = false;
    const auto isSpace = [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; };
    const auto finish = [&] {
        if (inWord)
            words.push_back(std::move(word));
        word.clear();
        inWord = false;
    };
    if (shell == CMakeShell::Windows) {
        bool quoted = false;
        for (std::size_t i = 0; i < fragment.size();) {
            const char c = fragment[i];
            if (strict && (c == '%' || c == '!' || (!quoted && std::string_view("&|<>^()").find(c) != fragment.npos)))
                return unsupported();
            if (c == '\\') {
                std::size_t slashes = 0;
                while (i < fragment.size() && fragment[i] == '\\') {
                    ++slashes;
                    ++i;
                }
                inWord = true;
                if (i < fragment.size() && fragment[i] == '"') {
                    word.append(slashes / 2, '\\');
                    if (slashes % 2 == 1) {
                        word += '"';
                        ++i;
                    }
                } else {
                    word.append(slashes, '\\');
                }
                continue;
            }
            if (c == '"') {
                inWord = true;
                if (quoted && i + 1 < fragment.size() && fragment[i + 1] == '"') {
                    word += '"'; // "" inside quotes: a literal quote.
                    i += 2;
                    continue;
                }
                quoted = !quoted;
                ++i;
                continue;
            }
            if (!quoted && isSpace(c)) {
                finish();
                ++i;
                continue;
            }
            word += c;
            inWord = true;
            ++i;
        }
        if (strict && quoted)
            return unsupported();
        finish();
        return words;
    }
    for (std::size_t i = 0; i < fragment.size(); ++i) {
        const char c = fragment[i];
        if (isSpace(c)) {
            finish();
        } else if (c == '\'') {
            inWord = true;
            for (++i; i < fragment.size() && fragment[i] != '\''; ++i)
                word += fragment[i];
            if (strict && i == fragment.size())
                return unsupported();
        } else if (c == '"') {
            inWord = true;
            for (++i; i < fragment.size() && fragment[i] != '"'; ++i) {
                if (fragment[i] == '\\' && i + 1 < fragment.size() &&
                    std::string_view("$`\"\\\n").find(fragment[i + 1]) != std::string_view::npos) {
                    ++i;
                    if (fragment[i] == '\n')
                        continue;
                } else if (strict && (fragment[i] == '$' || fragment[i] == '`')) {
                    return unsupported();
                }
                word += fragment[i];
            }
            if (strict && i == fragment.size())
                return unsupported();
        } else if (c == '\\' && i + 1 < fragment.size()) {
            inWord = true;
            ++i;
            if (fragment[i] != '\n')
                word += fragment[i];
        } else {
            if (strict &&
                (std::string_view("&|;<>()[*?{}$`\\").find(c) != fragment.npos || (!inWord && (c == '~' || c == '#'))))
                return unsupported();
            inWord = true;
            word += c;
        }
    }
    finish();
    return words;
}
} // namespace

std::vector<std::string> splitCompileCommandFragment(std::string_view fragment, CMakeShell shell) {
    return *splitCompileCommand(fragment, shell, false);
}

Result<std::vector<std::string>> parseCompileCommandInvocation(std::string_view command, CMakeShell shell) {
    return splitCompileCommand(command, shell, true);
}

std::vector<CMakeCompileCommand> synthesizeCMakeCompileCommands(const CMakeProject& project,
                                                                const CMakeCommandOptions& options) {
    std::vector<CMakeCompileCommand> commands;
    for (std::size_t t = 0; t < project.targets.size(); ++t) {
        const CMakeTarget& target = project.targets[t];
        for (const CMakeSource& source : target.sources) {
            if (!source.compileGroup || *source.compileGroup >= target.compileGroups.size())
                continue;
            const CMakeCompileGroup& group = target.compileGroups[*source.compileGroup];
            if (!isCLanguage(group.language))
                continue;
            auto arguments = commandFor(project, group, source.path, false, options);
            if (!arguments)
                continue;
            commands.push_back(CMakeCompileCommand{.directory = workingDirectory(project),
                                                   .file = source.path,
                                                   .arguments = std::move(*arguments),
                                                   .target = t});
        }
    }
    return commands;
}

std::vector<std::size_t> cmakeTargetsListing(const CMakeProject& project, std::string_view file) {
    const std::string path = normalizedOrSelf(file);
    std::vector<std::size_t> owners;
    for (std::size_t t = 0; t < project.targets.size(); ++t) {
        const auto& sources = project.targets[t].sources;
        if (std::ranges::any_of(sources, [&](const CMakeSource& source) { return samePath(source.path, path); }))
            owners.push_back(t);
    }
    return owners;
}

std::optional<CMakeCompileCommand> cmakeCommandInTarget(const CMakeProject& project, std::size_t targetIndex,
                                                        std::string_view file, const CMakeCommandOptions& options) {
    if (targetIndex >= project.targets.size())
        return std::nullopt;
    const CMakeTarget& target = project.targets[targetIndex];
    const std::string path = normalizedOrSelf(file);
    // A source the target compiles keeps its own group.
    for (const CMakeSource& source : target.sources) {
        if (!source.compileGroup || *source.compileGroup >= target.compileGroups.size() || !samePath(source.path, path))
            continue;
        const CMakeCompileGroup& group = target.compileGroups[*source.compileGroup];
        if (!isCLanguage(group.language))
            return std::nullopt;
        auto arguments = commandFor(project, group, path, false, options);
        if (!arguments)
            return std::nullopt;
        return CMakeCompileCommand{.directory = workingDirectory(project),
                                   .file = path,
                                   .arguments = std::move(*arguments),
                                   .target = targetIndex};
    }
    // A header: the group of the first non-generated compiled source, C++ before C.
    const CMakeCompileGroup* chosen = nullptr;
    for (const std::string_view language :
         {std::string_view("CXX"), std::string_view("OBJCXX"), std::string_view("CUDA"), std::string_view("C"),
          std::string_view("OBJC")}) {
        for (const CMakeSource& source : target.sources) {
            if (source.generated || !source.compileGroup || *source.compileGroup >= target.compileGroups.size())
                continue;
            const CMakeCompileGroup& group = target.compileGroups[*source.compileGroup];
            if (equalsIgnoringCase(group.language, language)) {
                chosen = &group;
                break;
            }
        }
        if (chosen)
            break;
    }
    if (!chosen)
        return std::nullopt;
    auto arguments = commandFor(project, *chosen, path, true, options);
    if (!arguments)
        return std::nullopt;
    return CMakeCompileCommand{.directory = workingDirectory(project),
                               .file = path,
                               .arguments = std::move(*arguments),
                               .target = targetIndex};
}

} // namespace frost::project
