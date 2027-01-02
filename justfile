# List available recipes
default:
    @just --list

# Configure CMake Release build directory
configure:
    cmake -B build -DCMAKE_BUILD_TYPE=Release

# Build headless C++20 runtime, tests, conformance adapter, and benchmark suite
build: configure
    cmake --build build -j

# Run CTest unit test suite in Release mode
test: build
    ctest --test-dir build --output-on-failure

# Build and run tests under AddressSanitizer and UndefinedBehaviorSanitizer
test-sanitizers:
    cmake -B build-san -DCMAKE_BUILD_TYPE=Debug -DOMNIBUF_ENABLE_SANITIZERS=ON
    cmake --build build-san --target test_unreal_adapters test_unreal_edge_cases conformance_unreal -j
    ctest --test-dir build-san --output-on-failure

# Run the language-independent OmniBuf conformance suite (blind + Unreal struct tiers)
conformance adapter="./build/conformance_unreal": build
    #!/usr/bin/env bash
    set -euo pipefail
    if [[ -n "${CONFORMANCE_RUNNER:-}" ]]; then
        RUNNER="$CONFORMANCE_RUNNER"
    elif [[ -x "../omnibuf-go/bin/conformance-runner" ]]; then
        RUNNER="../omnibuf-go/bin/conformance-runner"
    elif command -v conformance-runner >/dev/null 2>&1; then
        RUNNER="conformance-runner"
    elif command -v go >/dev/null 2>&1; then
        exec go run github.com/omnibuf/omnibuf-go/cmd/conformance-runner@v0.2.17 -tier blind,struct "{{adapter}}"
    else
        echo "conformance-runner binary not found; set CONFORMANCE_RUNNER or install conformance-runner" >&2
        exit 1
    fi
    "$RUNNER" -tier blind,struct "{{adapter}}"

# Run reproducible PeerUpdate benchmarks (-O3 -DNDEBUG) and emit testdata/benchmarks.json
bench: build
    ./build/bench_unreal

# Sync vendored header-only C++20 OmniBuf runtime from sibling omnibuf-cpp repository
sync-cpp src="../omnibuf-cpp/include/omnibuf":
    #!/usr/bin/env bash
    set -euo pipefail
    dst="Source/OmniBuf/ThirdParty/omnibuf/include/omnibuf"
    mkdir -p "$dst"
    for f in blind.hpp decoder.hpp descriptor.hpp encoder.hpp field0.hpp omnibuf.hpp opaque.hpp simd.hpp struct_codec.hpp utf8.hpp varint.hpp; do
        cp "{{src}}/$f" "$dst/$f"
    done
    echo "Synced OmniBuf C++20 headers from {{src}} to $dst"

# Format plugin C++20 sources, tests, shims, and benchmarks with clang-format
fmt:
    #!/usr/bin/env bash
    set -euo pipefail
    CF="$(command -v clang-format || xcrun --find clang-format 2>/dev/null || true)"
    if [[ -z "$CF" ]]; then
        echo "clang-format not found" >&2
        exit 1
    fi
    "$CF" -i \
        Source/OmniBuf/Public/*.h \
        Source/OmniBuf/Private/*.cpp \
        tests/*.cpp \
        tests/ue_shims/*.h \
        tests/ue_shims/*/*.h \
        benchmarks/*.cpp \
        benchmarks/*.hpp

# Verify formatting matches .clang-format without modifying files
fmt-check:
    #!/usr/bin/env bash
    set -euo pipefail
    CF="$(command -v clang-format || xcrun --find clang-format 2>/dev/null || true)"
    if [[ -z "$CF" ]]; then
        echo "clang-format not found" >&2
        exit 1
    fi
    "$CF" --dry-run --Werror \
        Source/OmniBuf/Public/*.h \
        Source/OmniBuf/Private/*.cpp \
        tests/*.cpp \
        tests/ue_shims/*.h \
        tests/ue_shims/*/*.h \
        benchmarks/*.cpp \
        benchmarks/*.hpp

# Check formatting and strict C++20 compiler warnings (-Wall -Wextra -Werror)
lint: fmt-check
    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --clean-first -j

# Package a clean Unreal Engine plugin zip (dist/OmniBuf-UE5-<version>.zip)
pack-plugin version="":
    #!/usr/bin/env bash
    set -euo pipefail
    python3 - "{{version}}" <<'PY'
    import json, pathlib, shutil, sys, zipfile

    arg = sys.argv[1].strip()
    root = pathlib.Path(".")
    uplugin_path = root / "OmniBuf.uplugin"
    meta = json.loads(uplugin_path.read_text(encoding="utf-8"))
    if arg:
        zip_ver = arg
        semver = arg[1:] if arg.startswith("v") else arg
        meta["VersionName"] = semver
    else:
        zip_ver = meta["VersionName"]

    dist_dir = root / "dist"
    dist_dir.mkdir(parents=True, exist_ok=True)
    zip_path = dist_dir / f"OmniBuf-UE5-{zip_ver}.zip"
    if zip_path.exists():
        zip_path.unlink()

    files_to_pack = [
        (root / "Resources" / "Icon128.png", "OmniBuf/Resources/Icon128.png"),
        (root / "LICENSE", "OmniBuf/LICENSE"),
        (root / "README.md", "OmniBuf/README.md"),
    ]
    source_root = root / "Source"
    for p in sorted(source_root.rglob("*")):
        if p.is_file() and p.name != ".DS_Store":
            rel = p.relative_to(root).as_posix()
            files_to_pack.append((p, f"OmniBuf/{rel}"))

    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        uplugin_bytes = (json.dumps(meta, indent=2) + "\n").encode("utf-8")
        zi = zipfile.ZipInfo("OmniBuf/OmniBuf.uplugin", date_time=(2026, 1, 1, 0, 0, 0))
        zi.compress_type = zipfile.ZIP_DEFLATED
        zi.external_attr = 0o644 << 16
        zf.writestr(zi, uplugin_bytes)
        for src, arcname in sorted(files_to_pack, key=lambda x: x[1]):
            zi = zipfile.ZipInfo(arcname, date_time=(2026, 1, 1, 0, 0, 0))
            zi.compress_type = zipfile.ZIP_DEFLATED
            zi.external_attr = 0o644 << 16
            zf.writestr(zi, src.read_bytes())

    print(f"Packaged {zip_path} ({len(files_to_pack) + 1} files, VersionName={meta['VersionName']})")
    PY

# Full continuous integration gate
ci: lint test test-sanitizers conformance
