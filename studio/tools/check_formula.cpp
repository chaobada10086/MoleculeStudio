#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <fstream>
#include <string>

#include "app_paths.hpp"
#include "next/integration/session.hpp"
#include "formula.hpp"
#include "compound_catalog.hpp"
#include "chem_completion.hpp"
#include "formula_check.hpp"

int main(int argc, char** argv) {
    const std::string reportPath = (argc > 1 && argv[1]) ? std::string(argv[1]) : std::string();
    const int code = studio_checks::runFormulaCheck(reportPath);
    if (code == 0) {
        std::printf("formula_check: PASS\n");
    } else {
        std::fprintf(stderr, "formula_check: FAIL (exit=%d)\n", code);
    }
    return code;
}
