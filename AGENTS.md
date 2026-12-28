# Project Rules

- Do not use Unicode `U+2014` em-dash characters or their HTML named entity anywhere in source code, comments, or documentation.
- Avoid dramatic historical hooks, legacy-cost cliches, instructional conditional openers, parenthetical taxonomy headers, and rigid two-sentence paragraph templates.
- Mix short declarative sentences with longer technical explanations.
- Keep `Source/OmniBuf/ThirdParty/omnibuf/include/omnibuf/` synced verbatim from `omnibuf-cpp/include/omnibuf/` via `just sync-cpp`. Never hand-patch vendored runtime headers; place Unreal Engine adapters in `Source/OmniBuf/Public/`.
- Keep all plugin headers compilable under both Unreal Engine 5.3+ (`__UNREAL__`) and headless C++20 CMake builds with `-Wall -Wextra -Werror` and ASan/UBSan.
