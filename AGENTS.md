# AGENTS.md — bb-core 仓库开发规则

面向**在本仓库工作的 agent**。人类向总览见 `README.md`。

---

## 1. 这是什么项目

**BBCore（仓库 `bb-core`，朋友们简称 BB）**：C++14 的**通用容器库 + std 扩展**，纯 header-only
对外分发，供其他 C++14 项目按需引用（`find_package(bb-core CONFIG)`）。头文件按
类别放在子目录，组件覆盖七组：

- `stdx/`：Rust 风格的基础类型与 std 扩展——`Any`、`Optional`、`ViewPtr`、`StringView`、
  `Span`、`FunctionRef`、`Variant`、`Either`、`Bits`（rotl/rotr/popcount/byteSwap/countlZero/countrZero/
  hasSingleBit/bitCeil/bitFloor）、`Weak`（weak_ptr 视图）、`TypeTraits`（void_t/conjunction/isDetected/
  toUnderlying）、`Utility`（clamp/midpoint/bitCast/Unreachable/Likely）、`Numeric`（gcd/lcm/checkedCast/
  narrowCast/saturatingCast）、`Result`、`Unit`、`Cow`、`OnceCell`/`Lazy`、`Cell`/`RefCell`、`BitFlags`、
  `NonZero`、`SharedStr`、`ScopedGuard`。
- `collections/`：通用容器——`Bytes`/`BytesMut`、`SmallVec`、`StaticVector`（定容、绝不堆分配）、
  `IndexMap`、`SlotMap`、`BitSet`、`HashMap`/`HashSet`（开放寻址 + 线性探测）、`LruCache`、
  `Arena`（分块 bump allocator）、`UnionFind`（并查集）。
- `common/`：零依赖工具——`StringUtils`（大小写/trim/split/join/replaceAll/parseBool/parseFloat/
  formatByteSize/IntegerParser/CaseInsensitiveHash/CaseInsensitiveEqual）、`Env`、`MacroExpand`、
  `Random`、`StringBuilder`、`Time`（时钟/时间戳/Stopwatch/ISO-8601 格式化与解析）、
  `Version`（semver 2.0.0 解析与比较）。
- `concurrency/`：并发原语——阻塞式并发队列 `ConcurrentQueue`、无锁单生产者单消费者
  环形队列 `SpscQueue`、无锁多生产者单消费者队列 `MpscQueue`、`AtomicSharedPtr`、
  `Thread`/`ScopedThread`、数据绑定锁 `Mutex<T>`/`RwLock<T>`、协作取消 `StopSource`/`StopToken`/`StopCallback`、
  同步原语 `Latch`/`Barrier`/`CountingSemaphore`/`CondVar`、工作线程池 `ThreadPool`、MPMC 通道 `Channel<T>`。
- `cli/`：**命令行解析**——`CommandParser` / `CommandOption<T>` / `CommandFlag`，
  同时提供 Python argparse 风格的 `addArgument` / `parseArgs` / `CommandArgs`；
  值转换走 `CommandValue<T>` 特化（整数、浮点、bool、string、vector，以及自定义类型）；
  支持 git 风格子命令 `addSubcommand`、参数分组 `addArgumentGroup` / 互斥组
  `addMutuallyExclusiveGroup`（可 `required()`）、`.env()` / `.configKey()` 回退
  （优先级 CLI > env > config > 默认值，`setConfigLookup` 注入配置源）、
  `completionScript`（bash/zsh/fish 补全脚本）以及 `setVersion` / `--version` 短路。
- `encoding/`：**二进制编解码与哈希**——`ByteReader`/`ByteWriter`（显式大小端、LEB128/ZigZag Varint，
  对接 `Bytes`/`BytesMut`）、`Base64`（标准/URL-safe）、`Base32`（RFC 4648）、`Hex`（含 `hexDump`）、
  `BitReader`/`BitWriter`（MSB-first 位读写）、
  `urlEncode`/`urlDecode`/`formEncode`/`formDecode`/`parseQuery`、`Utf8`（校验与 codepoint 编解码）、
  `Uuid`（v4 生成/解析/格式化）、`fnv1a32`/`fnv1a64`、`crc32`、`crc32c`、`crc16CcittFalse`/`crc16Modbus`、
  `adler32`、`xxHash32`/`xxHash64`、`hashCombine`。
- `fs/`：**跨平台路径与文件系统**——`Path`（纯字符串、pathlib 风格：`/` 与 `\`、盘符、UNC、
  `join`/`parent`/`parents`/`stem`/`suffix`/`suffixes`/`withName`/`withSuffix`/`lexicallyNormal`、
  `asPosix`/`string`、`matches`/`globMatch` 通配、`relativeTo`/`commonPrefix`/`isWithin`）、`FileSystem`（统一返回
  `Result<T, std::string>` / `Result<Unit, std::string>` 的文件/目录读写、创建、删除、复制、重命名、
  列目录、当前/临时目录、`metadata` 含 mtime/isSymlink、`writeTextAtomic`/`writeBytesAtomic` 原子写；
  Windows 内部 UTF-8↔UTF-16 调宽字符 API，
  不引入 `<windows.h>`，不泄漏 Win32 宏）、`File`（RAII 句柄：read/write/writeAll/readAll/flush/seek/size/close）、
  `TempDir`/`TempFile`（唯一命名临时目录/文件，析构清理）。
- `config/`：**配置解析**——`ConfigParserFactory::create(ConfigType::Json/Yaml/Ini/Toml)`，jsoncpp /
  yaml-cpp 双实现可同时编入，INI 与 TOML 实现零依赖、始终内置；实现走 `IConfig` 接口 + `BB_CONFIG_REGISTER`
  注册宏，下游可注册自定义实现（`ConfigParserFactory::create("myformat")`）；`ConfigValue<T>` 特化，
  支持嵌套路径、`get<T>(key, index)` 取数组元素、`BB_CONFIG_SERDE` 结构体解析
  （字段默认必选，`BB_OPT` 标记可选）、环境变量优先、写回；`ConfigFile` 提供
  `reloadIfChanged()` 热重载（内容变化且解析成功才原子替换，失败保留旧配置），
  `ConfigCli.hpp` 的 `bindConfig`/`makeConfigLookup` 把配置接到 CLI 的 `configKey` 回退。

**它不依赖任何框架运行时**：没有 pipeline、没有阶段调度框架——每个组件都能
独立使用，全部行为（拷贝、进出队、阻塞、唤醒）可以在单测、CI、甚至没装任何
框架的机器上验证。

测试代码统一放在 `tests/` 下（按组件分组），`*Test.cpp` 后缀自动归入 `bb-core-tests`；
`tests/config/` 例外，走独立的 `bb-core-config-tests-*` target（json/yaml 需要可选后端，
`bb-core-config-tests-toml` 覆盖 TOML + ConfigFile/ConfigCli，INI 走 `bb-core-config-tests-ini`）。
第三方依赖：googletest（单测）、google benchmark（基准），以及可选的 jsoncpp /
yaml-cpp（`config/` 后端），都通过 `cmake/3rdparty/*.cmake` 的 FetchContent 引入。

| 路径 | 作用 |
| --- | --- |
| `include/bbcore/stdx/` | Rust 风格基础类型 / std 扩展（Any、Optional、ViewPtr、StringView、Span、FunctionRef、Variant、Either、Bits、Weak、TypeTraits、Utility、Numeric、Result、Unit、Cow、OnceCell、Cell、RefCell、BitFlags、NonZero、SharedStr、ScopedGuard） |
| `include/bbcore/common/` | 通用工具（StringUtils：大小写/trim/split/join/parseBool/parseFloat/formatByteSize/IntegerParser；Env：getEnv；MacroExpand：BB_PASTE 最多 32 参数；Random、StringBuilder、Time、Version） |
| `include/bbcore/collections/` | 通用容器（Bytes、SmallVec、StaticVector、IndexMap、SlotMap、BitSet、HashMap、HashSet、LruCache、Arena、UnionFind） |
| `include/bbcore/concurrency/` | 并发原语（ConcurrentQueue、SpscQueue、MpscQueue、AtomicSharedPtr、Thread/ScopedThread、ThreadPool、Channel、CondVar、Mutex/RwLock、StopToken、Latch/Barrier/CountingSemaphore） |
| `include/bbcore/cli/` | 命令行解析（CommandParser、CommandOption&lt;T&gt;、CommandFlag、CommandValue&lt;T&gt;、CommandGroup、子命令、env/config 回退、shell 补全） |
| `include/bbcore/encoding/` | 二进制编解码与哈希（BinaryCodec、Base64、Base32、Hex、Hash、BitStream、Url、Utf8、Uuid） |
| `include/bbcore/fs/` | 跨平台路径与文件系统（Path 含 glob/relativeTo/commonPrefix/isWithin、FileSystem 含 FileMetadata/原子写、File、TempDir） |
| `include/bbcore/config/` | 配置解析（ConfigParserFactory、IConfig、ConfigRegistry、ConfigSerde、ConfigTypes、ConfigValue、ConfigFile、ConfigCli、detail/ConfigParser、detail/KeyPath、detail/JsonConfig、detail/YamlConfig、detail/IniConfig、detail/TomlConfig） |
| `tests/` | 单测（按组件分组：stdx/common/collections/concurrency/cli/encoding/fs 自动编译进 `bb-core-tests`；config 走独立 target `bb-core-config-tests-custom/ini/toml/json/yaml/both`） |
| `benchmarks/` | Google Benchmark（同样按组件分组）+ `benchmark_main.cpp` |
| `examples/consumer/` | 独立下游工程：`find_package(bb-core CONFIG)`，只对着 `cmake --install` 的前缀构建，不进入本树 |
| `cmake/` | `include.cmake`、`Utils.cmake`、`Summary.cmake`、`3rdparty/*.cmake`、`bb-coreConfig.cmake.in` |
| `.github/workflows/ci.yml` | Linux（gcc/clang）与 Windows（MSVC）构建 + 单测 + 安装消费 + 基准冒烟；另有两个 Linux sanitizer job（ASan+UBSan 全量单测、TSan 并发用例） |

### 代码地图（改哪里找哪里）

| 想改的东西 | 文件 |
| --- | --- |
| Any / Optional / ViewPtr / StringView | `include/bbcore/stdx/Any.hpp`、`include/bbcore/stdx/Optional.hpp`、`include/bbcore/stdx/ViewPtr.hpp`、`include/bbcore/stdx/StringView.hpp` |
| Span / FunctionRef / Variant | `include/bbcore/stdx/Span.hpp`、`include/bbcore/stdx/FunctionRef.hpp`、`include/bbcore/stdx/Variant.hpp` |
| Either<L,R> / 位运算 / Weak | `include/bbcore/stdx/Either.hpp`、`include/bbcore/stdx/Bits.hpp`、`include/bbcore/stdx/Weak.hpp` |
| TypeTraits / Utility / Numeric | `include/bbcore/stdx/TypeTraits.hpp`、`include/bbcore/stdx/Utility.hpp`、`include/bbcore/stdx/Numeric.hpp` |
| Random / StringBuilder / Time / Version | `include/bbcore/common/Random.hpp`、`include/bbcore/common/StringBuilder.hpp`、`include/bbcore/common/Time.hpp`、`include/bbcore/common/Version.hpp` |
| Result / Unit / Config（Rust 风格） | `include/bbcore/stdx/Result.hpp`、`include/bbcore/stdx/Unit.hpp`、`include/bbcore/CompilerFeatures.hpp` |
| ScopedGuard / OnScopeExit | `include/bbcore/stdx/ScopedGuard.hpp` |
| Cow（Borrowed/Owned） | `include/bbcore/stdx/Cow.hpp` |
| OnceCell / Lazy | `include/bbcore/stdx/OnceCell.hpp` |
| Cell / RefCell（内部可变性） | `include/bbcore/stdx/Cell.hpp` |
| Bytes / BytesMut | `include/bbcore/collections/Bytes.hpp` |
| BitFlags | `include/bbcore/stdx/BitFlags.hpp` |
| NonZero | `include/bbcore/stdx/NonZero.hpp` |
| SmallVec / StaticVector | `include/bbcore/collections/SmallVec.hpp`、`include/bbcore/collections/StaticVector.hpp` |
| UnionFind（并查集） | `include/bbcore/collections/UnionFind.hpp` |
| AtomicSharedPtr | `include/bbcore/concurrency/AtomicSharedPtr.hpp` |
| SharedStr | `include/bbcore/stdx/SharedStr.hpp` |
| IndexMap | `include/bbcore/collections/IndexMap.hpp` |
| SlotMap | `include/bbcore/collections/SlotMap.hpp` |
| BitSet（动态位集） | `include/bbcore/collections/BitSet.hpp` |
| HashMap / HashSet / LruCache / Arena | `include/bbcore/collections/HashMap.hpp`、`HashSet.hpp`、`LruCache.hpp`、`Arena.hpp` |
| 命令行解析（含子命令/分组/回退/补全） | `include/bbcore/cli/CommandParser.hpp` |
| 二进制编解码与哈希 | `include/bbcore/encoding/BinaryCodec.hpp`、`Base64.hpp`、`Base32.hpp`、`Hex.hpp`、`Hash.hpp` |
| 位流 / URL 百分号编码与查询串 / UTF-8 / UUID | `include/bbcore/encoding/BitStream.hpp`、`Url.hpp`、`Utf8.hpp`、`Uuid.hpp` |
| 跨平台路径与文件系统（含 glob 通配 / 路径关系 / 原子写） | `include/bbcore/fs/Path.hpp`、`include/bbcore/fs/FileSystem.hpp` |
| File 句柄 / 临时目录与文件 | `include/bbcore/fs/File.hpp`、`include/bbcore/fs/TempDir.hpp` |
| 配置解析 | `include/bbcore/config/ConfigParserFactory.hpp`（对外入口）+ `IConfig.hpp`（配置接口）+ `ConfigRegistry.hpp`（注册表/宏）+ `ConfigSerde.hpp`（结构体注册宏）+ `ConfigTypes.hpp` / `ConfigValue.hpp` + `detail/ConfigParser.hpp`（内部 facade）/ `detail/KeyPath.hpp` / `detail/JsonConfig.hpp` / `detail/YamlConfig.hpp` / `detail/IniConfig.hpp` / `detail/TomlConfig.hpp` / `detail/FileIo.hpp`（UTF-8 路径文件读写） |
| 配置热重载 / CLI 配置绑定 | `include/bbcore/config/ConfigFile.hpp`、`include/bbcore/config/ConfigCli.hpp` |
| 并发队列 / 无锁 SPSC 环形队列 | `include/bbcore/concurrency/ConcurrentQueue.hpp` / `SpscQueue.hpp` |
| 无锁 MPSC 环形队列 | `include/bbcore/concurrency/MpscQueue.hpp` |
| Thread / ScopedThread（RAII 线程） | `include/bbcore/concurrency/Thread.hpp` |
| Mutex / RwLock（Rust 风格数据绑定锁） | `include/bbcore/concurrency/Mutex.hpp`、`include/bbcore/concurrency/RwLock.hpp` |
| StopSource / StopToken / StopCallback | `include/bbcore/concurrency/StopToken.hpp` |
| Latch / Barrier / CountingSemaphore | `include/bbcore/concurrency/Sync.hpp` |
| CondVar（条件变量，支持谓词/超时/StopToken） | `include/bbcore/concurrency/CondVar.hpp` |
| ThreadPool（固定工作线程池，submit 返回 future） | `include/bbcore/concurrency/ThreadPool.hpp` |
| Channel&lt;T&gt;（有界/无界 MPMC 通道，支持 close 与超时） | `include/bbcore/concurrency/Channel.hpp` |
| 发布规则（包导出 / target 拆分） | 根 `CMakeLists.txt` 的 `bb_core_add_component` 与 install 部分 + `cmake/bb-coreConfig.cmake.in` |
| 单测 | `tests/**/*Test.cpp`（按组件分组，任何 `*Test.cpp` 都会被自动编译进 `bb-core-tests`） |
| 基准 | `benchmarks/**/Benchmark*.cpp` |

### 命名约定

- 类的私有 / 受保护数据成员：`m_` + lowerCamelCase（例如 `m_value`、`m_heapMode`、
  `m_sharedBorrows`、`m_writePos`），不再使用尾部下划线（`value_`）。
- 公开聚合 struct 的字段（队列的 `Stats`）保持无前缀 lowerCamelCase，它们是对外数据 API。
- 函数、参数、局部变量：lowerCamelCase，无前缀。类内静态常量用 `k` + CamelCase
  （如 `kBitsPerWord`）；类型名用 CamelCase。

特别注意：`SpscQueue` 的环形缓冲里 head/tail 按 cache line 隔开（wake-up handshake
是 Dekker 型 StoreLoad），改热点索引时必须同步改 padding，否则会退化成
false-sharing 且竞态唤醒泄漏，动它们之前先读类注释再动测试里的压力用例。

---

## 2. 构建

**C++14**（根 `CMakeLists.txt:7` → `set(CMAKE_CXX_STANDARD 14)`）。构建目录统一叫
`build`，不要用 `build-release` 之类名字。

```bash
# 配置（默认 WITH_TESTING/WITH_BENCHMARK 都是 ON）
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
# 增量构建
cmake --build build --parallel 16
```

`config/` 默认不参与构建；需要时加 `-DWITH_CONFIG=ON`，内置后端再选
`-DWITH_CONFIG_JSONCPP=ON` 或 `-DWITH_CONFIG_YAMLCPP=ON`（只用自定义实现时
两个都不选）。INI 与 TOML 实现零依赖、始终内置，`-DWITH_CONFIG=ON` 即可用
`ConfigType::Ini` 与 `ConfigType::Toml`。依赖通过 `cmake/3rdparty/jsoncpp.cmake` / `yamlcpp.cmake` 的
FetchContent 拉取（jsoncpp 1.9.5 / yaml-cpp 0.8.0）。

`bb-core-tests`、`bb-core-benchmarks` 这些 first-party 目标
由 `cmake/Utils.cmake` 的 `bb_core_enable_warnings` 强制
`-Wall -Wextra -Werror`（GCC/Clang）或 `/W4 /WX`（MSVC）；新增代码必须零警告。
导出给下游的 header-only target 不带这些 flag，避免把警告策略强加给消费者。

产物：`build/tests/bb-core-tests(.exe)`（单测）、
`build/benchmarks/bb-core-benchmarks`（基准，联网或离线源码）。header-only 库本身没有
产物；`examples/consumer` 是独立工程，永远不进入树内构建，只由 CI 在
`cmake --install` 之后用 `find_package` 消费。

### CMake target 拆分

库是 header-only，所有 target 都是 `INTERFACE`。根 `CMakeLists.txt` 用
`bb_core_add_component(<name>)` 生成构建树 target `bb-core-<name>`，并用
`EXPORT_NAME` 让安装后导出为 `BB::Core::<name>`：

| 构建树 target | 导出名 | 头文件 | 依赖 |
| --- | --- | --- | --- |
| `bb-core-stdx` | `BB::Core::stdx` | `CompilerFeatures.hpp` + `stdx/*.hpp` | — |
| `bb-core-common` | `BB::Core::common` | `common/*.hpp` | — |
| `bb-core-collections` | `BB::Core::collections` | `collections/*.hpp` | `stdx` |
| `bb-core-concurrency` | `BB::Core::concurrency` | `concurrency/*.hpp` | `stdx` |
| `bb-core-cli` | `BB::Core::cli` | `cli/*.hpp` | `stdx` |
| `bb-core-encoding` | `BB::Core::encoding` | `encoding/*.hpp` | `stdx` + `collections` |
| `bb-core-fs` | `BB::Core::fs` | `fs/*.hpp` | `stdx` + `collections` |
| `bb-core-config` | `BB::Core::config` | `config/*.hpp` | `stdx` + `common` + `cli` + jsoncpp / yaml-cpp |
| `bb-core` | `BB::Core` | 聚合（不含 config） | 上面七个 |

- `CompilerFeatures.hpp` 归 `stdx`；`common` 是零依赖工具层；`collections`/`concurrency`/`cli`
  都依赖 `stdx`（SlotMap、队列用 `Optional`，CLI 用 `Any`/`Result`/`Config`）；
  `encoding`/`fs` 依赖 `stdx` + `collections`（`Bytes`/`BytesMut`），`config` 依赖
  `stdx` + `common` + `cli`（`ConfigCli.hpp` 适配 `CommandParser::ConfigLookup`）。
- `bb-core-tests`、`bb-core-benchmarks` 直接链接功能 target，不链聚合
  target——这样 include 路径或依赖漏了会在构建期暴露。
- 新增组件时：`bb_core_add_component(<name>)` → 按真实 include 关系补
  `target_link_libraries` → 加进 `install(TARGETS ...)` → 同步 README/AGENTS。
- 头文件仍整树安装（`install(DIRECTORY include/bbcore ...)`），CMake 3.16 没有
  `FILE_SET`，不按 target 拆头文件。

### 安装 / 包导出

`cmake --install build --prefix <dir>` 必须产出
`include/bbcore/**/*.hpp`（保留分组子目录）、`lib/cmake/bb-core/bb-coreConfig.cmake`：它由
`cmake/bb-coreConfig.cmake.in` 加根 `CMakeLists.txt` 末尾的
`install(EXPORT bb-coreTargets ...)` 生成，导出 `BB::Core`（聚合）
以及按功能拆分的 `BB::Core::stdx`、`BB::Core::common`、`BB::Core::collections`、
`BB::Core::concurrency`、`BB::Core::cli`、`BB::Core::encoding`、`BB::Core::fs`。`CompilerFeatures.hpp` 归 `stdx`；
`collections`/`concurrency`/`cli` 都依赖 `stdx`，`encoding`/`fs` 还依赖 `collections`。
**没有任何第三方运行时依赖**（纯 C++ 头）。**这条路径有验收工程**：
`examples/consumer/`（独立工程，不在本树构建）就是用 `<prefix>` 做
`CMAKE_PREFIX_PATH` 编译并加载 Bytes/SpscQueue/fs，CI 每个 job 都跑一遍"安装 +
消费"，改导出规则后要保证它仍然通过。

### Windows（Clang 19 + Ninja，已实测）

CMake **不接受** MSYS 风格路径（`/c/Tools/ninja.exe`），必须传 Windows 路径：

```powershell
cmake -S . -B build -G Ninja `
      -DCMAKE_MAKE_PROGRAM=C:/Tools/ninja.exe `
      -DCMAKE_C_COMPILER=C:/Tools/clang+llvm-19.1.5-x86_64-pc-windows-msvc/bin/clang.exe `
      -DCMAKE_CXX_COMPILER=C:/Tools/clang+llvm-19.1.5-x86_64-pc-windows-msvc/bin/clang++.exe `
      -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Windows + Clang 的 GNU 驱动有一个已修好的坑，别回退：**CRT 不匹配**——clang 默认
静态 CRT，googletest 强制共享 CRT，链接报 `lld-link: error: /failifmismatch:
mismatch detected for 'RuntimeLibrary'`。根 `CMakeLists.txt` 给 `WIN32 + Clang +
非 MSVC` 加了 `add_compile_options(-fms-runtime-lib=dll)` 与
`add_link_options(-fms-runtime-lib=dll)`。

### Sanitizer 构建（CI 有独立 job）

CI 在 Ubuntu + clang 上跑两个 sanitizer job：ASan+UBSan 跑全部单测，TSan 只跑并发用例
（`ConcurrentQueueTest`、`SpscQueueTest`、`MpscQueueTest`、
`ThreadTest`、`ScopedThreadTest`、`ThreadPoolTest`、`ChannelTest`、`CondVarTest`、
`AtomicSharedPtrTest`、`MutexTest`、`RwLockTest`、`StopTokenTest`、`SyncTest`）。本地复现：

```bash
cmake -S . -B build-sanitize -G Ninja -DCMAKE_BUILD_TYPE=Debug \
      -DWITH_BENCHMARK=OFF \
      -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -O1 -g -fno-omit-frame-pointer" \
      -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build-sanitize --parallel
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  ctest --test-dir build-sanitize --output-on-failure
```

TSan 把 `-fsanitize=address,undefined` 换成 `-fsanitize=thread`，并用 `GTEST_FILTER`
限定为上面那组并发 suite。sanitizer 构建目录用 `build-sanitize`，不要覆盖日常 `build`。

### 离线构建

依赖走 `FetchContent`：googletest 固定 commit `03597a01ee50ed33e9dfd640b249b4be3799d395`
（URL 下载 zip）、google benchmark v1.8.0（`GoogleBenchmark`）。
`-DFETCHCONTENT_FULLY_DISCONNECTED=ON` **不行**：别名目标
`GTest::gtest` / `benchmark::benchmark` 不会生成。离线时显式指向本地源码：

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
      -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=C:/Code/3rdparty/googletest-1.15.2 \
      -DFETCHCONTENT_SOURCE_DIR_GOOGLEBENCHMARK=C:/Code/3rdparty/benchmark-1.8.0
```

——本机 `C:/Code/3rdparty/googletest-1.15.2` 当 GOOGLETEST 源，
`C:/Code/3rdparty/benchmark-1.8.0` 当 GOOGLEBENCHMARK 源，两者都离线可用，所以本机
`WITH_BENCHMARK=ON` 也能编、能跑。注意 benchmark 1.8.0 没有
`benchmark::SkipWithError`，要写 `state.SkipWithError(...)`。

---

## 3. 测试与基准

```bash
ctest --test-dir build --output-on-failure
./build/tests/bb-core-tests                 # 直接跑
./build/benchmarks/bb-core-benchmarks --benchmark_min_time=0.05s   # 联网/离线源码时
```

- 当前 suite：`AnyTest`、`OptionalThrowingTest`、`ResultTest`、`UnitTest`、
  `ScopedGuardTest`、`CowTest`、`OnceCellTest`、`CellTest`、`RefCellTest`、`LazyTest`、
  `BitFlagsTest`、`NonZeroTest`、`SharedStrTest`、`StringViewTest`、`SpanTest`、
  `FunctionRefTest`、`VariantTest`、`EitherTest`、`BitsTest`、`TypeTraitsTest`、
  `UtilityTest`、`NumericTest`、`WeakTest`、
  `RandomTest`、`StringBuilderTest`、`StringUtilsTest`、`TimeTest`、`VersionTest`、
  `BytesTest`、`BytesMutTest`、`SmallVecTest`、`StaticVectorTest`、`IndexMapTest`、`SlotMapTest`、
  `BitSetTest`、`HashMapTest`、`HashSetTest`、`LruCacheTest`、`ArenaTest`、`UnionFindTest`、
  `ConcurrentQueueTest`、`SpscQueueTest`、`MpscQueueTest`、`AtomicSharedPtrTest`、
  `ThreadTest`、`ScopedThreadTest`、`ThreadPoolTest`、`ChannelTest`、`CondVarTest`、
  `MutexTest`、`RwLockTest`、`StopTokenTest`、`SyncTest`、
  `CommandParserTest`、`CommandValueTest`、`CommandArgsTest`、`SubcommandTest`、
  `CommandGroupsTest`、`CommandFallbackTest`、`CommandCompletionTest`、`CommandRobustnessTest`、
  `BinaryCodecTest`、`Base64HexTest`、`Base32Test`、`HashTest`、`BitStreamTest`、`UrlTest`、`Utf8Test`、
  `UuidTest`、`PathTest`、`FileSystemTest`、`FileTest`、`TempDirTest`、
  `ConfigParserTest`、`ConfigValueTest`、`ConfigSerdeTest`、`IniConfigTest`、
  `TomlConfigTest`、`TomlConfigWriteTest`、`ConfigFileTest`、`ConfigCliTest`。
- 改头（解析、队列、唤醒）**必须**跑测试；不要为了变绿去改测试语义，
  要么修实现，要么先说明测试断言本身错了。
- 基准冒烟（CI 同款）：
  `./build/benchmarks/bb-core-benchmarks --benchmark_min_time=0.01s --benchmark_filter=BM_BytesCopy`。

---

## 4. 硬规则（务必遵守）

1. **不要自动 `git commit` / `git push`**，除非用户明确说"提交/推送"。
   本仓库的首次提交是因为用户在初始化时明确要求建仓库。
2. **C++14**，不用 C++17+ 语法（结构化绑定、`if constexpr`、`std::optional`、
   `std::string_view`、inline 变量、if-init 等）。
3. **构建目录固定为 `build`**。
4. 改完必须验证：构建退出码 0 + `bb-core-tests` 全绿；**跑了就说跑了，没跑就
明确说没跑**。
5. **行尾**：提交前比对 `git diff --stat` 与 `git diff --stat --ignore-cr-at-eol`，
   避免 CRLF 假 diff。
6. **清单格式变更要同步**：改头接口时同步更新 `README.md`、`AGENTS.md`、
   单测（`tests/**/*Test.cpp` 三处必须一起改）。
7. 汇报带**数字 + 命令原文**；拿不准标"未确认"，不要猜。
