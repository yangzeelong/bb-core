# BBCore (bb-core): Header-Only C++14 Foundation Library

[![ci](https://github.com/yangzeelong/bb-core/actions/workflows/ci.yml/badge.svg)](https://github.com/yangzeelong/bb-core/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)
[![C++_Version](https://img.shields.io/badge/C++-14%2B-blue.svg)]()

**BBCore** (repo `bb-core`, friends call it **BB**) is a header-only C++14 foundation library
providing lightweight containers, utilities, type abstractions, concurrency
primitives, a command-line parser (`cli/`), a cross-platform path/filesystem layer
(`fs/`) and a config parser (`config/`).
Other C++14 projects consume it as a package.
Everything lives in the `bbcore::` namespace and installs with
`find_package(bb-core CONFIG)`.

The library is deliberately self-contained — it contains no framework runtime, no
pipeline, no executor and no scheduling. Every component is usable on its own, so
the whole surface (copies, detach, queues, blocking, wake-up) runs in unit tests,
in CI, or on a machine with nothing else installed. Third-party dependencies
(googletest for tests, Google Benchmark for benchmarks) are build-time only and
never enter the installed package.

## Features

The include tree mirrors the API groups — `stdx/`, `collections/`,
`concurrency/`, `cli/`, `encoding/`, `fs/`, `config/` — while the namespace stays
flat (`bbcore::`) and every header is included individually.

### `stdx/` — Rust-inspired std extensions

*   **Type-erased variant** — `bbcore::Any` is a simplified, C++14-compatible
    `std::any`: typed lookup, deep copy on copy.
*   **Rust-style optional** — `Optional<T>` uses manual placement construction with
    exception-safe `reset()`/assignment (global namespace on purpose, to match the
    interface it was originally extracted from), plus `map` / `andThen` / `filter` /
    `take` / `replace` and value comparison.
*   **Non-owning pointer view** — `ViewPtr<T>` is a zero-cost wrapper explicitly
    modelling "I don't own it", with `std::hash` support for unordered containers.
*   **Non-owning string view** — `bbcore::StringView` is a C++14 stand-in for
    `std::string_view`: a constexpr-friendly view over any character buffer with
    substring, compare, find/rfind and prefix/suffix checks. It never allocates,
    keeps embedded NUL bytes, and provides `std::hash` plus an `_sv` literal.
*   **Rust-style result** — `bbcore::Result<T, E>` with a `Result<void, E>`
    specialization, `map` / `mapErr` / `andThen` / `unwrapOr`, plus `ok` / `err` /
    `expect` / `expectErr` / `unwrapOrElse` / `isOkAnd` / `isErrAnd` / `mapOr` /
    `orElse`, and a `Unit` type for empty payloads. C++14, no exceptions required.
*   **Rust-style Cow** — `bbcore::Cow<T>` is either borrowed or owned; reads
    are free and the first `toMut()` deep-copies, the same contract as
    `std::borrow::Cow`.
*   **Lazy initialization** — `OnceCell<T>` initializes at most once through a
    factory (thread-safe `std::call_once`), `Lazy<T>` wraps it behind `*`/`->`.
*   **Interior mutability** — `Cell<T>` hands out copies and can be updated through
    a const reference, while `RefCell<T>` adds Rust-style runtime borrow checking:
    many shared borrows or one mutable borrow at a time, with throwing `borrow()` /
    `borrowMut()` and non-throwing `tryBorrow()` / `tryBorrowMut()` variants.
*   **Typed bit flags** — `BitFlags<Enum>` wraps an enum's bit pattern with
    `contains` / `insert` / `remove` and `|`, `&`, `^`, `~` operators.
*   **Non-zero integers** — `NonZero<T>` encodes the "never zero" invariant;
    `TryNew` returns an empty `Optional` instead of asserting.
*   **Shared strings** — `SharedStr` is `Arc<str>`: immutable, cheap to clone and
    slice, with content comparison and `SharedStrHash` (FNV-1a 64, identical to
    `StringViewHash` for the same content) for unordered containers.
*   **Scope guard** — `ScopedGuard` / `OnScopeExit` runs a callable on scope exit
    unless dismissed, for rollback and cleanup paths that must not be forgotten.
*   **Contiguous slice view** — `bbcore::Span<T>` is a C++14 dynamic-extent stand-in
    for `std::span<T>`: non-owning view over arrays, `std::array`, `std::vector`,
    `SmallVec` or pointer+length, with `first` / `last` / `subspan`, `asBytes` /
    `asWritableBytes`, and `makeSpan`.
*   **Non-owning callable view** — `bbcore::FunctionRef<R(Args...)>` (and `const`
    variant) is a zero-allocation, two-pointer view over any callable matching a
    signature, suitable for synchronous callbacks without `std::function` overhead.
*   **Type-safe tagged union** — `bbcore::Variant<Ts...>` is a C++14 stand-in for
    `std::variant<Ts...>`: unique alternative types, `Monostate`, `InPlaceTypeT` /
    `InPlaceIndexT`, `holdsAlternative` / `get` / `getIf`, `visit`, and
    `makeOverloaded` for multi-lambda visitation.
*   **Two-alternative sum type** — `Either<L, R>` holds a `Left` or a `Right`
    value (`isLeft` / `isRight`, `leftValue` / `rightValue`, `match` for
    handlers, copy/move/exception-safe; wrong-side access throws
    `BadEitherAccess`).
*   **Bit-level helpers** — `rotl`, `rotr`, `popcount`, `byteSwap`, `countlZero`,
    `countrZero`, `hasSingleBit`, `bitCeil` and `bitFloor` for unsigned integers
    up to 64 bits, with shift counts taken modulo the width and no signed overflow.
*   **Type traits & utilities** — `TypeTraits.hpp` (`void_t`, `conjunction`,
    `disjunction`, `negation`, `isDetected`, `toUnderlying`) and `Utility.hpp`
    (`clamp`, overflow-safe `midpoint`, `asConst`, `size` / `data`, `bitCast`,
    `Unreachable`, `Likely` / `Unlikely`, `assumeAligned`).
*   **Numeric helpers** — `Numeric.hpp` provides `gcd` / `lcm`, `checkedCast`
    (returns `Result`), compile-time-checked `narrowCast` and `saturatingCast`.
*   **Weak view** — `Weak<T>` wraps `std::weak_ptr<T>` (construct from or assign
    a `std::shared_ptr<T>`, `lock()`, `expired()`, `useCount()`, `reset()`).

### `common/` — shared helpers

*   **String utilities** — `StringUtils.hpp` provides `toLower` / `toUpper`,
    `trim` / `trimStart` / `trimEnd`, `startsWith` / `endsWith` / `contains`,
    `replaceAll`, `split`, `join`, `parseBool`, `parseFloat`, `floatToText`,
    `IntegerParser<T>` and `CaseInsensitiveHash` / `CaseInsensitiveEqual` for
    ASCII case-insensitive `HashMap` / `HashSet` keys. `parseFloat` and
    `IntegerParser` reject surrounding whitespace, so call `trim()` first when
    it is acceptable.
*   **Environment & macros** — `Env.hpp` (`getEnv`), `MacroExpand.hpp`
    (`BB_PASTE` up to 32 arguments).
*   **Random & time** — `Random` (seeded `std::mt19937_64` wrapper with
    uniform integers, doubles, booleans, byte filling and shuffling);
    `Time.hpp` (`steadyNow` / `systemNow`, `unixMillis` / `unixSeconds`,
    `monotonicNanos` / `monotonicMillis`, `Stopwatch`, ISO-8601 formatting and
    `parseIso8601`, the exact inverse of `formatIso8601`: UTC only, mandatory
    `Z`, fixed three-digit milliseconds, no leap seconds).
*   **String builder** — `StringBuilder` chains appends of strings, chars and
    arithmetic values without pulling in `std::format`.
*   **Byte sizes & versions** — `formatByteSize(bytes, binary)` renders
    `1536 → "1.5 KiB"` (or `"1.5 KB"` in decimal mode); `Version` parses and
    compares semver 2.0.0 (`1.2.3-rc.1 < 1.10.0`, build metadata ignored).

### `collections/` — general-purpose containers

*   **Ref-counted byte buffers** — `Bytes` clones and slices share storage,
    `BytesMut` grows mutably and `freeze()` hands the buffer over without copying.
*   **Small vectors** — `SmallVec<T, N>` stores up to `N` elements inline and
    promotes to a heap vector on the first overflow, like Rust's `smallvec`.
*   **Fixed-capacity vector** — `StaticVector<T, N>` never allocates: `pushBack`
    returns false and `emplaceBack` returns nullptr once full, so the storage
    guarantee is stronger than `SmallVec`'s inline-then-heap behaviour.
*   **Disjoint sets** — `UnionFind` provides path-compressed `find`, union by
    rank, `connected` and a live component `count`.
*   **Insertion-ordered map** — `IndexMap<K, V>` is a hash map that iterates in
    insertion order, with O(1) `swapErase` and order-preserving `erase`.
*   **Stable slots** — `SlotMap<T>` hands out generation-tagged `SlotKey`s, so a
    stale key can never alias a reused slot (`clear` invalidates every key).
*   **Growable bitset** — `BitSet` is a dynamically sized bit vector stored in
    64-bit words: `insert` / `remove` / `contains`, automatic growth, `count`,
    `nextSetBit` iteration and bitwise `&`, `|`, `^`, `~` operators.
*   **Flat hash containers** — `HashMap<K, V>` / `HashSet<K>` use open
    addressing with linear probing, tombstones and a 0.75 load factor; keys and
    values live in one contiguous slot array.
*   **LRU cache** — `LruCache<K, V>` pairs a hash lookup with a recency-ordered
    list, with `get` / `put`, `contains`, `erase`, `clear` and capacity
    eviction.
*   **Arena allocator** — `Arena` bump-allocates from heap blocks in LIFO order,
    with `allocate(size, alignment)`, `create<T>(args...)` and `reset()` that
    destroys registered objects in reverse creation order and frees every block.

### `concurrency/` — queues, threads and shared ownership

*   **Blocking concurrent queue** — `ConcurrentQueue<T>` is a mutex/condition-variable
    bounded or unbounded MPMC queue with shutdown wake-up, FIFO order and lifetime counters.
*   **Lock-free SPSC ring queue** — `SpscQueue<T>` is a bounded single-producer/
    single-consumer ring buffer with cache-line-padded hot indices, Dekker-correct
    wake-up handshake and a spin/condition-variable blocking path. A non-positive
    capacity transparently falls back to `ConcurrentQueue`.
*   **Atomic shared_ptr** — `AtomicSharedPtr<T>` is a C++14 stand-in for C++20's
    `std::atomic<std::shared_ptr<T>>` (mutex-based load/store/exchange/CAS).
*   **Bounded lock-free MPSC queue** — `MpscQueue<T>` is a multi-producer /
    single-consumer ring buffer: producers reserve slots through a CAS and publish
    with a release sequence word, the consumer recycles them. `waitAndPop()` parks
    the consumer on a condition variable that producers only touch when it is
    idle, and `close()` wakes a blocked consumer and rejects new pushes.
*   **Join-on-destroy threads** — `Thread` is a move-only RAII wrapper around
    `std::thread` that joins in its destructor instead of terminating the process;
    `ScopedThread` is the non-movable, non-detachable variant for structured
    concurrency, so a worker can never outlive its scope.
*   **Data-owning locks** — `Mutex<T>` and writer-preferring `RwLock<T>` pair a
    lock with the protected value (Rust style) so callers can only access `T`
    through RAII guards (`MutexGuard` / `ReadGuard` / `WriteGuard`), with
    `tryLock` / `tryRead` / `tryWrite` and `withLock` / `withRead` / `withWrite`.
*   **Cooperative cancellation** — `StopSource`, `StopToken`, and `StopCallback`
    backport C++20 cooperative cancellation with lock-free `stopRequested()`
    checks and thread-safe RAII callback registration/deregistration.
*   **Synchronization primitives** — `Latch`, reusable `Barrier<CompletionFn>`,
    and `CountingSemaphore` (with `tryAcquireFor` / `tryAcquireUntil`) backport
    C++20 synchronization primitives on pure C++14 standard library facilities.
*   **Condition variable** — `CondVar` pairs with `std::mutex` /
    `std::unique_lock` and adds predicate, `waitFor` / `waitUntil`, and
    `StopToken`-aware wait overloads (a stop request wakes every waiter).
*   **Thread pool** — `ThreadPool` owns a fixed set of workers, `submit(fn, args...)`
    returns `std::future` (task exceptions land in the future), and
    `shutdown()` / the destructor reject new tasks, drain queued ones and join.
*   **Channels** — `Channel<T>` is an MPMC FIFO with unbounded (capacity 0) or
    bounded capacity, blocking / `try` / timed send and recv, and sticky
    `close()` that wakes blocked senders/receivers while letting receivers drain
    items queued before the close.

### `cli/` — command-line parsing

*   **Python-argparse-style parser** — `CommandParser` registers typed arguments
    with `addArgument<int>("--port", "-p").defaultValue(8080).help("listen port")`
    and flags with `addFlag("--verbose", "-v")`; `parseArgs()` accepts `argc/argv`
    or a `std::vector<std::string>` and returns a namespace-like `CommandArgs`.
    Read values with `args.get<int>("port")`, check `args.isSet("port")` /
    `args.helpRequested()`, and render `usage()` / `help()`.
*   **Template value conversion** — `CommandValue<T>` is the customization point:
    built-in specializations cover integers (with range checks), floating point,
    `bool`, `std::string` and `std::vector<T>` (comma-separated); specialize it to
    parse your own type.
*   **Supported syntax** — `--name value`, `--name=value`, `-n value`, `-nvalue`,
    `-n=value`, combined short flags (`-vq`), `--` and an automatic `--help`.
*   **Subcommands** — `addSubcommand("clone", "clone a repository")` returns a
    child parser; the first non-option token names the subcommand, its results
    live in `args.subcommand()` / `args.subArgs()`, and nested subcommands are
    supported.
*   **Groups and mutually exclusive groups** — `addArgumentGroup(title, help)`
    organizes help output; `addMutuallyExclusiveGroup(title, help)` rejects more
    than one set member and can be marked `.required()`. Members are declared on
    the group with `addArgument` / `addFlag`. A `CommandParser` is
    non-copyable and non-movable, and duplicate argument names are rejected.
*   **Environment and config fallbacks** — `.env("APP_PORT")` and
    `.configKey("server.port")` (with `setConfigLookup(...)`) fill options not
    given on the command line; precedence is CLI > env > config > default.
    `isSet(name)` therefore means "provided by CLI, env or config rather than
    defaulted". A lookup that reports an error fails the parse instead of
    silently defaulting. Positional arguments cannot use fallbacks, and a failed
    builder call rolls the registration back.
*   **Shell completion** — `completionScript(CompletionShell::Bash|Zsh|Fish)` (or
    the string overload `"bash"` / `"zsh"` / `"fish"`) generates a completion
    script covering option/flag names, subcommands and option value guards.
*   **`--help` short-circuits** — a top-level `--help` wins over anything that
    follows it, including unknown options, unknown subcommands and surplus
    positionals. Floating-point values must be finite and inside the target
    type's range (NaN/Inf/overflow are rejected).
*   **`--version`** — `setVersion("1.2.3")` registers `--version`, which
    short-circuits like `--help` and is reported through
    `versionRequested()` / `versionText()`; `--help` wins when both appear, and
    a subcommand `--version` bubbles up to the top-level parser.

### `encoding/` — binary codecs and non-cryptographic hashing

*   **Binary reader / writer** — `bbcore::encoding::ByteReader` and `ByteWriter`
    provide explicit big/little-endian integer and IEEE-754 float I/O, LEB128
    unsigned varint and ZigZag signed varint codecs, and raw byte/string reads
    backed by `Bytes` / `BytesMut` with bounds-checked `Result` returns.
*   **Base64 & Hex** — `base64Encode` / `base64Decode` (standard and URL-safe)
    and `hexEncode` / `hexEncodeUpper` / `hexDecode` with strict validation;
    `hexDump` renders `xxd -g1`-style offset/hex/ASCII lines.
*   **Base32** — `base32Encode` / `base32Decode` (RFC 4648 alphabet, padded
    output, case-insensitive and unpadded input, strict trailing-bit checks).
*   **Hashing & checksums** — `fnv1a32`, `fnv1a64`, incremental IEEE 802.3
    `crc32` / `crc32Update`, incremental Castagnoli `crc32c` / `crc32cUpdate`,
    `crc16CcittFalse` / `crc16Modbus` (with `*Update`), `adler32` /
    `adler32Update`, seedable `xxHash32` / `xxHash64`
    (`xxHash32WithSeed` / `xxHash64WithSeed`), and `hashCombine` for composite
    unordered keys.
*   **Bit packing** — `BitWriter` / `BitReader` pack values MSB-first
    (`writeBits(value, count)` / `readBits(count)` up to 64 bits), with
    `writeBit` / `readBit`, `alignToByte` and bounds-checked reads.
*   **Percent-encoding & query strings** — `urlEncode` / `urlDecode` (RFC 3986
    unreserved set), `formEncode` / `formDecode` (`+` for space), and
    `parseQuery()` returning ordered `QueryParam` entries (duplicates kept,
    flags without `=` marked by `hasValue == false`).
*   **UTF-8** — `isValidUtf8`, `decodeUtf8` / `nextCodepoint` (strict: rejects
    overlongs, surrogates and values above U+10FFFF), `encodeUtf8` and
    `appendUtf8`.
*   **UUID** — `Uuid` generates RFC 4122 v4 identifiers from `std::random_device`
    (no platform headers), parses the 36-character text form case-insensitively,
    formats back to lowercase, and provides `UuidHash` for unordered containers.

### `fs/` — cross-platform paths and file operations

*   **Path value type** — `bbcore::fs::Path` is a pure-string, pathlib-flavoured
    path: it understands both `/` and `\` separators, Windows drive prefixes and
    UNC roots on every host; supports `operator/` / `join`, `parent` / `parents`,
    `name` / `stem` / `suffix` / `suffixes`, `withName` / `withSuffix`,
    `isAbsolute` / `isRelative`, `asPosix()` / `string()` (native separator) and
    `lexicallyNormal()`.
*   **Result-based filesystem helpers** — `exists`, `isFile`, `isDirectory`,
    `fileSize`, `createDirectory`, `createDirectories`, `remove`, `removeAll`,
    `rename`, `copyFile`, `currentPath`, `tempDirectoryPath`, `listDirectory`,
    `readText`, `writeText`, `readBytes` (into `Bytes`) and `writeBytes`. Every
    operation returns `Result<T, std::string>` (or `Result<Unit, std::string>`)
    with no exception/`error_code` overload pairs.
*   **Atomic writes** — `writeTextAtomic` / `writeBytesAtomic` write a uniquely
    named temporary next to the destination and replace it atomically, so a
    reader sees either the old or the complete new content; failures remove the
    temporary and the umask applies to the new file.
*   **Path relations** — `Path::relativeTo(base)` (error when the roots differ or
    the path is not under `base`), `commonPrefix(other)` and `isWithin(base)`
    compare whole segments, so `a/bc` is not inside `a/b`.
*   **UTF-8 on Windows, clean headers everywhere** — public paths are UTF-8
    `std::string` / `StringView`; the Windows implementation converts to UTF-16
    and calls wide CRT/Win32 APIs, without pulling `<windows.h>` or its macros
    into consumers.
*   **Metadata & glob matching** — `metadata(path)` returns a `FileMetadata`
    snapshot (`exists`, `isFile`, `isDirectory`, `isSymlink`, `size` and
    `modifiedTime` in Unix seconds; type/size/time follow symlinks); `Path::matches`
    and `globMatch` support `*`, `?`, `**`, `**/` and `[...]` classes over
    `/`-normalized paths.
*   **File handles** — `File::open(path, FileMode::Read|Write|Append|ReadWrite)`
    returns a move-only RAII handle with `read`, `write`, `writeAll`, `readAll`,
    `flush`, `seek` (begin/current/end), `size` and idempotent `close()`.
*   **Temporary paths** — `TempDir::create(prefix)` / `TempFile::create(prefix, suffix)` create
    uniquely named entries under `tempDirectoryPath()` with exclusive creation
    (prefix/suffix are restricted to safe file-name characters) and remove them on
    destruction (`remove()` reports errors explicitly); both are move-only.

### `config/` — configuration parsing

*   **jsoncpp / yaml-cpp implementations** — `ConfigParserFactory::create(ConfigType::Json)`
    returns a parser with one API for both. Define `BB_CONFIG_JSONCPP`
    and/or `BB_CONFIG_YAMLCPP` to compile them in; both can be enabled
    in the same application.
*   **INI implementation** — `ConfigParserFactory::create(ConfigType::Ini)` is
    always available and has no third-party dependency. Sections map to dotted
    paths (`[server]` + `port=8080` → `server.port`), values are untyped text,
    and comments are full-line `#` only. Arrays are comma-separated plain text:
    items are trimmed and may not be empty or contain a comma, so quotes are not
    an escape mechanism inside an array.
*   **TOML implementation** — `ConfigParserFactory::create(ConfigType::Toml)` is
    also built in with no third-party dependency (tables, arrays, inline tables,
    basic/literal and multi-line strings, comments, typed scalars).
*   **Hot reload** — `ConfigFile::open(path, type)` loads a file and exposes its
    `ConfigParser`; `reloadIfChanged()` re-reads the file and swaps the backend
    into the existing parser only when content changed and parsed cleanly
    (errors keep the last good configuration active; `parser()` references stay
    valid). `reload()` forces a reparse, `valid()` reports moved-from objects,
    and directory paths / read errors are rejected instead of parsing as empty.
*   **CLI binding** — `ConfigCli.hpp` provides `bindConfig(cli, config)` /
    `makeConfigLookup(config)` so CLI options with `.configKey("...")` fall back
    to the parsed configuration (CLI > env > config > default). Scalar values
    bind scalar options, arrays bind `std::vector<T>` options, missing keys fall
    back to the default and other lookup errors fail the parse. Temporaries are
    rejected at compile time because the lookup holds a reference.
*   **Custom implementations** — implement `IConfig` and register it under any
    name with `BB_CONFIG_REGISTER("myformat", MyConfig)`, then use
    `ConfigParserFactory::create("myformat")`. No built-in implementation has to be
    compiled in, so a downstream project can ship its own format without
    pulling in jsoncpp / yaml-cpp.
*   **Struct parsing** — register a struct with
    `BB_CONFIG_SERDE(ServerConfig, host, port, BB_OPT(tls))`, then
    `parser.get<ServerConfig>("server")` / `parser.set<ServerConfig>("server", cfg)`
    read and write it field by field. Fields are required by default; `BB_OPT`
    marks optional ones.
*   **Typed access** — `get<T>("a.b.c")`, `get<T>("list", 1)` for array elements,
    `getEnvFirst<T>("APP_PORT", "port")`, `getOr<T>("missing", 8080)`, `has("a.b")`;
    nested paths are supported.
*   **Custom types** — `ConfigValue<T>` is the customization point (string, bool,
    integers, floating point, `vector<T>`, or your own type).
*   **Write-back** — `set<T>(key, value)` + `save(path)`; node types are preserved
    so numbers are not written as strings.

## Quick Start

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 16
ctest --test-dir build --output-on-failure
```

First-party test and benchmark targets compile warnings-as-errors
(`-Wall -Wextra -Werror` on GCC/Clang, `/W4 /WX` on MSVC); the exported header-only
target itself stays free of these flags.

The checked-in `examples/consumer/` project is a standalone downstream user: point it
at an install prefix with `find_package(bb-core CONFIG)` — exactly what the CI does
for every change:

```bash
cmake --install build --prefix <dir>
cmake -S examples/consumer -B consumer-build -DCMAKE_PREFIX_PATH=<dir>
cmake --build consumer-build
./consumer-build/consumer
```

`examples/consumer/CMakeLists.txt` defaults the single-config build type to
Release (matching the shipped package); pass `-DCMAKE_BUILD_TYPE=Debug` etc. to
override.

## CMake Targets

The library is header-only, so every target is an `INTERFACE` target. Depend on
the narrowest group you need, or on the umbrella target:

| Target | Headers | Depends on |
| --- | --- | --- |
| `BB::Core::stdx` | `CompilerFeatures.hpp`, `stdx/*.hpp` | — |
| `BB::Core::common` | `common/*.hpp` | — |
| `BB::Core::collections` | `collections/*.hpp` | `BB::Core::stdx` |
| `BB::Core::concurrency` | `concurrency/*.hpp` | `BB::Core::stdx` |
| `BB::Core::cli` | `cli/*.hpp` | `BB::Core::stdx` |
| `BB::Core::encoding` | `encoding/*.hpp` | `BB::Core::stdx`, `BB::Core::collections` |
| `BB::Core::fs` | `fs/*.hpp` | `BB::Core::stdx`, `BB::Core::collections` |
| `BB::Core::config` | `config/*.hpp` | `BB::Core::stdx`, `BB::Core::common`, `BB::Core::cli` + jsoncpp / yaml-cpp (INI and TOML need neither) |
| `BB::Core` | all of the above except `config` (umbrella) | the group targets |

```cmake
find_package(bb-core CONFIG REQUIRED)

target_link_libraries(app PRIVATE BB::Core::stdx)   # only stdx
target_link_libraries(app PRIVATE BB::Core)         # everything
```

The in-tree build uses the same split: `bb-core-tests` and
`bb-core-benchmarks` link the group targets directly, so a broken
include path or a missing dependency fails the build instead of hiding behind
the umbrella.

`config/` is opt-in. Configure with `-DWITH_CONFIG=ON`; add
`-DWITH_CONFIG_JSONCPP=ON` and/or `-DWITH_CONFIG_YAMLCPP=ON` for the built-in
implementations (a project that only registers its own `IConfig` needs neither).
The INI and TOML implementations are built in and have no third-party
dependency, so `ConfigType::Ini` / `ConfigType::Toml` work with just
`-DWITH_CONFIG=ON`.
The dependencies are fetched with `FetchContent` (`cmake/3rdparty/jsoncpp.cmake`,
`cmake/3rdparty/yamlcpp.cmake`). `BB::Core` does not link
`BB::Core::config`, so the umbrella stays dependency-free.

The installed package ships the config headers but not jsoncpp / yaml-cpp
themselves, so a downstream project that uses the built-in implementations must
provide those two libraries (and define `BB_CONFIG_JSONCPP` /
`BB_CONFIG_YAMLCPP` itself). A project that registers only its own `IConfig`
needs neither. The INI and TOML implementations need no extra library.

## Repository Layout

| Path | Contents |
| --- | --- |
| `include/bbcore/stdx/` | Rust-inspired std extensions: `Any.hpp`, `Optional.hpp`, `Result.hpp`, `Unit.hpp`, `Cow.hpp`, `Cell.hpp`, `OnceCell.hpp`, `BitFlags.hpp`, `NonZero.hpp`, `ScopedGuard.hpp`, `SharedStr.hpp`, `StringView.hpp`, `ViewPtr.hpp`, `Span.hpp`, `FunctionRef.hpp`, `Variant.hpp`, `Either.hpp`, `Bits.hpp`, `Weak.hpp`, `TypeTraits.hpp`, `Utility.hpp`, `Numeric.hpp` |
| `include/bbcore/common/` | Shared helpers: `StringUtils.hpp` (case/trim/split/join/parse helpers, `formatByteSize`, `IntegerParser<T>`), `Env.hpp` (`getEnv`), `MacroExpand.hpp` (`BB_PASTE` up to 32 args), `Random.hpp`, `StringBuilder.hpp`, `Time.hpp`, `Version.hpp` |
| `include/bbcore/collections/` | General-purpose containers: `Bytes.hpp`, `SmallVec.hpp`, `StaticVector.hpp`, `IndexMap.hpp`, `SlotMap.hpp`, `BitSet.hpp`, `HashMap.hpp`, `HashSet.hpp`, `LruCache.hpp`, `Arena.hpp`, `UnionFind.hpp` |
| `include/bbcore/concurrency/` | Queues, threads and shared ownership: `ConcurrentQueue.hpp`, `SpscQueue.hpp`, `MpscQueue.hpp`, `AtomicSharedPtr.hpp`, `Thread.hpp`, `ThreadPool.hpp`, `Channel.hpp`, `CondVar.hpp`, `Mutex.hpp`, `RwLock.hpp`, `StopToken.hpp`, `Sync.hpp` |
| `include/bbcore/cli/` | Command-line parsing: `CommandParser.hpp` (`CommandParser`, `CommandOption<T>`, `CommandFlag`, `CommandValue<T>`, `CommandArgs`, groups, subcommands, env/config fallback, shell completion) |
| `include/bbcore/encoding/` | Binary codecs and hashing: `BinaryCodec.hpp` (`ByteReader`, `ByteWriter`), `Base64.hpp`, `Base32.hpp`, `Hex.hpp`, `Hash.hpp` (`fnv1a32`/`fnv1a64`, `crc32`, `crc32c`, `crc16CcittFalse`/`crc16Modbus`, `adler32`, `xxHash32`/`xxHash64`, `hashCombine`), `BitStream.hpp`, `Url.hpp`, `Utf8.hpp`, `Uuid.hpp` |
| `include/bbcore/fs/` | Cross-platform paths and file operations: `Path.hpp` (`Path`, glob matching), `FileSystem.hpp` (filesystem helpers, `FileMetadata`), `File.hpp`, `TempDir.hpp` |
| `include/bbcore/config/` | Configuration parsing: `ConfigParserFactory.hpp` (public entry), `IConfig.hpp` (config interface), `ConfigRegistry.hpp` (registry + macro), `ConfigSerde.hpp` (struct registration), `ConfigTypes.hpp`, `ConfigValue.hpp`, `ConfigFile.hpp` (hot reload), `ConfigCli.hpp` (CLI fallback binding), `detail/ConfigParser.hpp` (internal facade), `detail/KeyPath.hpp`, `detail/JsonConfig.hpp`, `detail/YamlConfig.hpp`, `detail/IniConfig.hpp`, `detail/TomlConfig.hpp`, `detail/FileIo.hpp` (UTF-8 path file helpers) |
| `include/bbcore/CompilerFeatures.hpp` | `BB_NODISCARD` feature shim shared by the headers |
| `tests/` | GoogleTest sources grouped by component (`stdx/`, `common/`, `collections/`, `concurrency/`, `cli/`, `encoding/`, `fs/`, `config/`) + `gtest_main.cpp` runner |
| `benchmarks/` | `benchmark_main.cpp` + Google Benchmark suites grouped by component (`stdx/`, `collections/`, `concurrency/`) |
| `examples/consumer/` | Standalone downstream project: `find_package(bb-core CONFIG)` + install prefix |
| `cmake/` | `include.cmake`, `Utils.cmake`, `Summary.cmake`, `3rdparty/*.cmake`, `bb-coreConfig.cmake.in` |
| `.github/workflows/ci.yml` | Linux (gcc, clang) and Windows (MSVC) build + test + install-consume + benchmark smoke; Linux sanitizer jobs (ASan+UBSan, TSan) |

## Testing & Benchmarking

```bash
ctest --test-dir build --output-on-failure                            # 2 tests: unit tests + benchmarks
./build/benchmarks/bb-core-benchmarks --benchmark_min_time=0.05s   # standalone benchmark run
```

Current suites: `AnyTest`, `OptionalThrowingTest`, `ResultTest`, `UnitTest`,
`ScopedGuardTest`, `CowTest`, `OnceCellTest`, `CellTest`, `RefCellTest`,
`LazyTest`, `BitFlagsTest`, `NonZeroTest`, `SharedStrTest`, `StringViewTest`,
`SpanTest`, `FunctionRefTest`, `VariantTest`, `EitherTest`, `BitsTest`,
`TypeTraitsTest`, `UtilityTest`, `NumericTest`,
`WeakTest`, `RandomTest`, `StringBuilderTest`, `StringUtilsTest`, `TimeTest`,
`VersionTest`,
`BytesTest`, `BytesMutTest`, `SmallVecTest`, `StaticVectorTest`, `IndexMapTest`,
`SlotMapTest`, `BitSetTest`, `HashMapTest`, `HashSetTest`, `LruCacheTest`,
`ArenaTest`, `UnionFindTest`,
`ConcurrentQueueTest`, `SpscQueueTest`, `MpscQueueTest`, `AtomicSharedPtrTest`,
`ThreadTest`, `ScopedThreadTest`, `ThreadPoolTest`, `ChannelTest`,
`CondVarTest`, `MutexTest`, `RwLockTest`, `StopTokenTest`, `SyncTest`,
`CommandParserTest`, `CommandValueTest`, `CommandArgsTest`, `SubcommandTest`,
`CommandGroupsTest`, `CommandFallbackTest`, `CommandCompletionTest`,
`BinaryCodecTest`, `Base64HexTest`, `Base32Test`, `HashTest`, `BitStreamTest`,
`UrlTest`, `Utf8Test`, `UuidTest`, `PathTest`, `FileSystemTest`, `FileTest`,
`TempDirTest`,
`ConfigParserTest`, `ConfigValueTest`, `ConfigSerdeTest`, `IniConfigTest`,
`TomlConfigTest`, `TomlConfigWriteTest`, `ConfigFileTest`, `ConfigCliTest`.
Test sources
are found by suffix: any `*Test.cpp` under `tests/` is compiled into
`bb-core-tests`, so a new test file is picked up automatically.

Offline builds can reuse a local google benchmark source tree with
`-DFETCHCONTENT_SOURCE_DIR_GOOGLEBENCHMARK=<googlebenchmark-src>` and a local
googletest tree with `-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=<googletest-src>`.

## Package

`cmake --install build --prefix <dir>` installs
`include/bbcore/**/*.hpp` (headers keep their group sub-directories) and
`lib/cmake/bb-core/bb-coreConfig.cmake`, which exports the umbrella
`BB::Core` plus the per-group targets listed in
[CMake Targets](#cmake-targets). There is no third-party runtime dependency —
the package is pure C++ headers, so a downstream `find_package(bb-core CONFIG)`
pulls nothing extra.

## License

MIT — see [LICENSE](LICENSE). Copyright (c) 2026 yangzeelong.
