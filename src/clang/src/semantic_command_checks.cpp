// SPDX-License-Identifier: Apache-2.0
// Authored CPP-8 shared admission checks using its actual constructor/adjusters, not policy copies.
#include "semantic_command.hpp"

#include <algorithm>
#include <filesystem>
#include <system_error>

namespace frost::clang_engine {
int checkSemanticCommand(std::string_view resourceDirectory) {
#ifdef _WIN32
    const std::string root = "C:/frost-semantic-admission";
#else
    const std::string root = "/frost-semantic-admission";
#endif
    const auto makeRequest = [&](const std::string& projectRoot, const std::string& directory, const std::string& file,
                                 const std::vector<std::string>& arguments) {
        llvm::json::Array argv;
        for (const auto& argument : arguments)
            argv.push_back(argument);
        llvm::json::Array rows;
        rows.push_back(llvm::json::Object{{"directory", directory}, {"file", file}, {"arguments", std::move(argv)}});
        std::string database;
        llvm::raw_string_ostream stream(database);
        stream << llvm::json::Value(std::move(rows));
        stream.flush();
        return llvm::json::Object{{"projectRoot", projectRoot},
                                  {"compilationDatabase", database},
                                  {"commandIndex", 0},
                                  {"configuration", "same-display-label"}};
    };
    const auto request = [&](const std::vector<std::string>& arguments) {
        return makeRequest(root, root, root + "/unit.cpp", arguments);
    };
    const auto fail = [](llvm::StringRef message) {
        llvm::errs() << message << '\n';
        return 1;
    };
    const auto hasArg = [](const std::vector<std::string>& args, llvm::StringRef value) {
        return std::ranges::find(args, value) != args.end();
    };
    const auto hasPair = [](const std::vector<std::string>& args, llvm::StringRef first, llvm::StringRef second) {
        for (std::size_t i = 0; i + 1 < args.size(); ++i) {
            if (args[i] == first && args[i + 1] == second)
                return true;
        }
        return false;
    };
    std::string error;
    auto before = semanticCommand(
        request({"clang++", "-DVARIANT=1", "-c", root + "/unit.cpp", "-o", "output.o", "-MMD", "-MF", "output.d"}),
        resourceDirectory, error);
    if (!before)
        return fail(error);
    const auto& arguments = before->command.CommandLine;
    for (const auto forbidden : {"-c", "-o", "output.o", "-MMD", "-MF", "output.d"})
        if (hasArg(arguments, forbidden))
            return fail("Output/dependency action survived semantic admission");
    if (!hasArg(arguments, "-fsyntax-only"))
        return fail("Semantic command is not syntax-only");
    auto variant = semanticCommand(
        request({"clang++", "-DVARIANT=2", "-c", root + "/unit.cpp", "-o", "output.o", "-MMD", "-MF", "output.d"}),
        resourceDirectory, error);
    if (!variant || variant->identity == before->identity)
        return fail("Distinct macro configurations collapsed");
    for (const auto& unsafe : std::vector<std::vector<std::string>>{{"-Xclang", "-load", "-Xclang", "plugin"},
                                                                    {"-Xclang=-load", "-Xclang=plugin"},
                                                                    {"--serialize-diagnostics", "diagnostics.dia"},
                                                                    {"-serialize-diagnostics=diagnostics.dia"},
                                                                    {"-ftime-trace=trace.json"},
                                                                    {"-save-temps"},
                                                                    {"@arguments.rsp"}}) {
        std::vector<std::string> args{"clang++", "-c", root + "/unit.cpp"};
        args.insert(args.end(), unsafe.begin(), unsafe.end());
        error.clear();
        if (semanticCommand(request(args), resourceDirectory, error) || error.empty())
            return fail("Unsafe semantic command was admitted");
    }

    // P0-3: Windows case-insensitive path containment, driver matching, and SnapshotFileSystem::keyFor().
#ifdef _WIN32
    {
        error.clear();
        auto mixedCase =
            semanticCommand(makeRequest("C:\\proj", "c:\\Proj", "c:\\Proj\\A.cpp", {"CL.EXE", "/c", "c:\\Proj\\A.cpp"}),
                            resourceDirectory, error);
        if (!mixedCase)
            return fail("Mixed-case Windows path/driver was rejected: " + error);
        if (!semantic::pathInside("c:\\Proj\\Sub\\H.h", "C:\\proj") ||
            semantic::pathInside("C:\\proj2\\A.cpp", "C:\\proj")) {
            return fail("Windows case-insensitive pathInside failed");
        }
        auto memFs = llvm::makeIntrusiveRefCnt<llvm::vfs::InMemoryFileSystem>();
        memFs->addFile("C:\\proj\\A.cpp", 0, llvm::MemoryBuffer::getMemBuffer("int x = 1;"));
        semantic::SnapshotFileSystem snapshot(memFs);
        if (!llvm::StringRef(snapshot.inputPath("c:\\Proj\\A.cpp")).starts_with("C:"))
            return fail("SnapshotFileSystem::keyFor did not normalize Windows drive letter case");
        if (!snapshot.openFileForRead("C:\\proj\\A.cpp"))
            return fail("SnapshotFileSystem failed to open initial Windows file");
        snapshot.frozen = true;
        auto reopened = snapshot.openFileForRead("c:\\Proj\\a.cpp");
        if (!reopened)
            return fail("Frozen SnapshotFileSystem failed case-insensitive lookup on Windows");
    }
#endif

    // P0-4: Scoped @response file expansion vs escaping, missing, and symlink-escaped rejection.
    {
        llvm::SmallString<256> tempRoot;
        if (llvm::sys::fs::createUniqueDirectory("frost-semantic-rsp", tempRoot))
            return fail("Failed to create temp directory for response-file checks");
        struct TempCleanup {
            llvm::SmallString<256> dir;
            ~TempCleanup() { static_cast<void>(llvm::sys::fs::remove_directories(dir)); }
        } cleanup{tempRoot};
        llvm::SmallString<256> projectDir(tempRoot);
        llvm::sys::path::append(projectDir, "project");
        llvm::SmallString<256> outsideDir(tempRoot);
        llvm::sys::path::append(outsideDir, "outside");
        if (llvm::sys::fs::create_directories(projectDir) || llvm::sys::fs::create_directories(outsideDir))
            return fail("Failed to create temp subdirectories for response-file checks");
        const auto writeText = [](llvm::StringRef path, llvm::StringRef content) {
            std::error_code ec;
            llvm::raw_fd_ostream out(path, ec, llvm::sys::fs::OF_Text);
            if (ec)
                return false;
            out << content;
            out.flush();
            return !out.has_error();
        };
        llvm::SmallString<256> unitPath(projectDir);
        llvm::sys::path::append(unitPath, "unit.cpp");
        llvm::SmallString<256> validRsp(projectDir);
        llvm::sys::path::append(validRsp, "flags.rsp");
        llvm::SmallString<256> outsideRsp(outsideDir);
        llvm::sys::path::append(outsideRsp, "secret.rsp");
        llvm::SmallString<256> escapeLink(projectDir);
        llvm::sys::path::append(escapeLink, "escape.rsp");
        if (!writeText(unitPath, "int main() { return 0; }\n") || !writeText(validRsp, "-DFROM_RSP=1\n") ||
            !writeText(outsideRsp, "-DSECRET=1\n")) {
            return fail("Failed to write response-file check fixtures");
        }
        const std::string projStr = projectDir.str().str();
        const std::string unitStr = unitPath.str().str();
        error.clear();
        auto expanded = semanticCommand(
            makeRequest(projStr, projStr, unitStr, {"clang++", "-c", unitStr, "@flags.rsp"}), resourceDirectory, error);
        if (!expanded)
            return fail("In-root response file was rejected: " + error);
        if (!hasArg(expanded->command.CommandLine, "-DFROM_RSP=1") ||
            hasArg(expanded->command.CommandLine, "@flags.rsp")) {
            return fail("In-root response file did not expand into command arguments");
        }
        error.clear();
        if (semanticCommand(
                makeRequest(projStr, projStr, unitStr, {"clang++", "-c", unitStr, "@../outside/secret.rsp"}),
                resourceDirectory, error) ||
            error.empty()) {
            return fail("Escaping response file was admitted");
        }
        error.clear();
        if (semanticCommand(makeRequest(projStr, projStr, unitStr, {"clang++", "-c", unitStr, "@missing.rsp"}),
                            resourceDirectory, error) ||
            error.empty()) {
            return fail("Missing response file was admitted");
        }
        std::error_code symlinkEc;
        std::filesystem::create_symlink(std::filesystem::path(outsideRsp.str().str()),
                                        std::filesystem::path(escapeLink.str().str()), symlinkEc);
        if (!symlinkEc) {
            error.clear();
            if (semanticCommand(makeRequest(projStr, projStr, unitStr, {"clang++", "-c", unitStr, "@escape.rsp"}),
                                resourceDirectory, error) ||
                error.empty()) {
                return fail("Symlink-escaped response file was admitted");
            }
        }
    }

    // P0-4: PCH translation, bare /Yu & /Yc preservation, /sourceDependencies & /ifcOutput stripping.
    {
        error.clear();
        auto msvcPch = semanticCommand(request({"cl.exe", "/c", "/Yupch.h", "/Fppch.pch", "/sourceDependencies",
                                                "deps.json", "/ifcOutput", "mod.ifc", root + "/unit.cpp"}),
                                       resourceDirectory, error);
        if (!msvcPch)
            return fail("MSVC PCH/dependency command was rejected: " + error);
        const auto& args = msvcPch->command.CommandLine;
        if (!hasArg(args, "/FIpch.h") || hasArg(args, "/Yupch.h") || hasArg(args, "/Fppch.pch"))
            return fail("MSVC /Yupch.h was not translated to /FIpch.h or /Fp survived");
        for (const auto dropped : {"/sourceDependencies", "deps.json", "/ifcOutput", "mod.ifc"}) {
            if (hasArg(args, dropped))
                return fail("MSVC dropped switch or its operand survived semantic admission");
        }

        // Bare /Yu and /Yc (for #pragma hdrstop) must not swallow the following source file operand.
        for (const auto bareFlag : {"/Yu", "/Yc"}) {
            error.clear();
            auto bare =
                semanticCommand(makeRequest(root, root, root + "/src/a.cpp", {"cl.exe", "/c", bareFlag, "src\\a.cpp"}),
                                resourceDirectory, error);
            if (!bare)
                return fail("MSVC bare /Yu or /Yc command was rejected: " + error);
            if (!hasArg(bare->command.CommandLine, "src\\a.cpp") ||
                hasArg(bare->command.CommandLine, "/FIsrc\\a.cpp") || hasArg(bare->command.CommandLine, bareFlag)) {
                return fail("MSVC bare /Yu or /Yc swallowed the following source file");
            }
        }

        error.clear();
        auto gnuPch = semanticCommand(request({"clang++", "-c", "-include-pch", "x.pch", root + "/unit.cpp"}),
                                      resourceDirectory, error);
        if (!gnuPch)
            return fail("GNU -include-pch command was rejected: " + error);
        if (hasArg(gnuPch->command.CommandLine, "-include-pch") ||
            !hasPair(gnuPch->command.CommandLine, "-include", "x")) {
            return fail("GNU -include-pch x.pch was not translated to -include x");
        }
    }

    // P0-4: Versioned, cross, and Intel drivers accepted; wrapper drivers rejected.
    {
        for (const auto driver : {"g++-14", "clang++-19", "arm-none-eabi-g++", "icx"}) {
            error.clear();
            if (!semanticCommand(request({driver, "-c", root + "/unit.cpp"}), resourceDirectory, error))
                return fail(std::string("Supported compiler driver was rejected: ") + driver + " (" + error + ")");
        }
        error.clear();
        if (semanticCommand(request({"ccache-g++", "-c", root + "/unit.cpp"}), resourceDirectory, error) ||
            error.empty()) {
            return fail("Wrapper driver ccache-g++ was admitted");
        }
    }
    llvm::json::Array ordered;
    const std::vector<std::string> names{"z.cpp", "a.cpp", "z.cpp"};
    for (std::size_t index = 0; index < names.size(); ++index)
        ordered.push_back(llvm::json::Object{{"directory", root},
                                             {"file", root + "/" + names[index]},
                                             {"arguments", llvm::json::Array{"clang++", "-c", root + "/" + names[index],
                                                                             "-DROW=" + std::to_string(index)}}});
    std::string orderedBytes;
    llvm::raw_string_ostream orderedStream(orderedBytes);
    orderedStream << llvm::json::Value(std::move(ordered));
    orderedStream.flush();
    for (std::size_t index = 0; index < names.size(); ++index) {
        auto selected = request({"clang++", "-c", root + "/unit.cpp"});
        selected["compilationDatabase"] = orderedBytes;
        selected["commandIndex"] = index;
        error.clear();
        auto command = semanticCommand(selected, resourceDirectory, error);
        if (!command)
            return fail(error);
        // The fixture stores portable separators, while the admitted command returns a native path.
        llvm::SmallString<128> expectedSource(root + "/" + names[index]);
        llvm::sys::path::native(expectedSource);
        if (command->command.Filename != expectedSource.str())
            return fail("Captured JSON command selected the wrong source file");
        if (std::ranges::find(command->command.CommandLine, "-DROW=" + std::to_string(index)) ==
            command->command.CommandLine.end())
            return fail("Captured JSON command row order was not preserved");
    }
    llvm::outs() << "semantic command admission checks passed\n";
    return 0;
}
} // namespace frost::clang_engine
