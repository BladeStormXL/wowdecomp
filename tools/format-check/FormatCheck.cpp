// FormatCheck: reads the modern files of a data folder with the readers of the client, and prints what they hold.
#include "Commands.h"

#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <io.h>
#include <string>
#include <vector>

namespace {

void Usage() {
    std::puts(
        "FormatCheck <data folder> [--threads <n>] [--out <folder>]\n"
        "    reads every modern file under the folder: tables (.db2), buildings (.wmo), terrain (.adt, .wdt, .wdl) and\n"
        "    models (.m2, .skin, .skel, .anim). Prints a table for each format, the files named by FileDataID with their\n"
        "    name and whether they exist, and counts of what the files use. --threads: at most that many threads (default:\n"
        "    as many as the processor has). --out: also writes the long lists there.\n"
        "FormatCheck dump <file.db2> [--text <field>,<field>...] [--fields]\n"
        "    prints the rows of one table: id, parent, then every field as the file stores it. --text names the text\n"
        "    fields, which a file that holds its texts inside the rows needs. --fields prints the layout instead: the\n"
        "    elements of each field and their width in the file.\n"
        "FormatCheck fuzz <data folder> [--seconds <n>] [--seed <n>] [--threads <n>]\n"
        "    feeds cut and altered copies of files of each kind to the readers, in memory.\n"
        "FormatCheck tables <folder> [--locale <four letters>] [--seconds <n>] [--seed <n>] [--threads <n>]\n"
        "    reads the tables the client holds as rows, each from its 3.3.5 file and its newer files together.");
}

} // namespace

int main(int argc, char** argv) {
    // The output is compared byte for byte with other tools: no line ending of the system.
    _setmode(_fileno(stdout), _O_BINARY);
    std::vector<std::string> arguments(argv + 1, argv + argc);
    if (arguments.empty() || arguments[0] == "--help" || arguments[0] == "-h") {
        Usage();
        return arguments.empty() ? 2 : 0;
    }
    if (arguments[0] == "dump") {
        return CommandDump(std::vector<std::string>(arguments.begin() + 1, arguments.end()));
    }
    if (arguments[0] == "fuzz") {
        return CommandFuzz(std::vector<std::string>(arguments.begin() + 1, arguments.end()));
    }
    if (arguments[0] == "tables") {
        return CommandTables(std::vector<std::string>(arguments.begin() + 1, arguments.end()));
    }
    return CommandCheck(arguments);
}
