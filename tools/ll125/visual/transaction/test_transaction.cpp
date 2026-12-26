// SPDX-License-Identifier: GPL-2.0-or-later
#include "transaction.h"
#include <iostream>

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    std::array<bl::transaction::Shot, 2> pair;
    try {
        pair = bl::transaction::validate_run(argv[1]);
        const std::filesystem::path root(argv[1]);
        if (bl::transaction::validate_shot(root / "0/") != pair[0] ||
            bl::transaction::validate_shot(root / "66/./") != pair[1])
            return 2;
    } catch (const std::runtime_error &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    // Return the actual decoded values for independent JSON checks in Python.
    for (const auto &shot : pair)
        for (const auto &[phase, record] : shot)
            std::cout << phase << ' ' << bl::transaction::encode(record) << '\n';
}
