# config/ — 配置解析

格式无关的配置解析：jsoncpp / yaml-cpp 双实现，运行时选择；INI 与 TOML 零依赖内置；下游可注册自定义实现；结构体可按字段解析；`ConfigFile` 支持内容变更热重载，`ConfigCli` 把配置绑定为 CLI 回退。

## 类图

```mermaid
classDiagram
    class ConfigParserFactory {
        +create(ConfigType) ConfigParser
        +create(string) ConfigParser
    }
    class ConfigParser {
        +parseFile(path) Result
        +parseString(text) Result
        +get~T~(key) Result
        +get~T~(key, index) Result
        +set~T~(key, value) Result
        +save(path) Result
    }
    class IConfig {
        <<interface>>
        +parseFile(path) ConfigStatus
        +parseString(text) ConfigStatus
        +has(key) bool
        +getString(key, out) ConfigStatus
        +getArray(key, out) ConfigStatus
        +setScalar(key, type, text) ConfigStatus
        +setArray(key, items) ConfigStatus
        +save(path) ConfigStatus
    }
    class JsonConfig
    class YamlConfig
    class IniConfig
    class TomlConfig
    class ConfigFile {
        +open(path, type)$ Result
        +valid() bool
        +parser() ConfigParser&
        +reload() Result
        +reloadIfChanged() Result
    }
    namespace ConfigCli {
        +makeConfigLookup(parser)$ ConfigLookup
        +bindConfig(cli, config)$ void
    }
    class ConfigRegistry {
        +registerConfig(name, factory)
        +create(name) IConfig
    }
    class ConfigSerde~T~ {
        +parse(parser, prefix) Result
        +write(parser, prefix, obj) Result
    }
    class ConfigValue~T~ {
        +parse(text) Result
        +toString(value) string
        +type() ConfigNodeType
    }
    class ConfigStatus {
        +Code code
        +string message
        +isOk() bool
    }

    ConfigParserFactory --> ConfigRegistry : uses
    ConfigParserFactory --> ConfigParser : creates
    ConfigParser --> IConfig : holds
    JsonConfig --|> IConfig
    YamlConfig --|> IConfig
    IniConfig --|> IConfig
    TomlConfig --|> IConfig
    ConfigFile --> ConfigParserFactory : creates
    ConfigFile --> ConfigParser : owns
    ConfigCli ..> ConfigParser : reads (free functions)
    ConfigParser ..> ConfigSerde : struct types
    ConfigParser ..> ConfigValue : scalar types
    IConfig ..> ConfigStatus : returns
```

## 类职责

| 类 | 文件 | 职责 |
| --- | --- | --- |
| `ConfigParserFactory` | `ConfigParserFactory.hpp` | 对外入口，`create(ConfigType)` / `create(name)` 返回 `ConfigParser` |
| `ConfigParser` | `detail/ConfigParser.hpp` | 内部 facade，`get<T>` / `set<T>` / `parseFile` / `save`；用户通过 `auto` 接收 |
| `IConfig` | `IConfig.hpp` | 配置接口，jsoncpp / yaml-cpp / 自定义实现实现它 |
| `ConfigRegistry` | `ConfigRegistry.hpp` | 实现注册表（name → factory，加锁）+ `BB_CONFIG_REGISTER` 宏 |
| `JsonConfig` | `detail/JsonConfig.hpp` | jsoncpp 实现 |
| `YamlConfig` | `detail/YamlConfig.hpp` | yaml-cpp 实现 |
| `IniConfig` | `detail/IniConfig.hpp` | 内置 INI 实现（零依赖，始终可用） |
| `TomlConfig` | `detail/TomlConfig.hpp` | 内置 TOML 实现（零依赖，始终可用） |
| `ConfigFile` | `ConfigFile.hpp` | 配置文件加载 + `reloadIfChanged()` 内容变更热重载（解析失败保留旧配置，`parser()` 引用在重载后仍有效；单线程轮询） |
| `ConfigCli`（自由函数） | `ConfigCli.hpp` | `makeConfigLookup` / `bindConfig` 把 `ConfigParser` 适配成 `CommandParser::ConfigLookup`（key 不存在→默认值；其它错误→解析失败） |
| `ConfigValue<T>` | `ConfigValue.hpp` | 单值转换（string ↔ T），特化点 |
| `ConfigSerde<T>` | `ConfigSerde.hpp` | 结构体字段解析，`BB_CONFIG_SERDE` 宏生成特化 |
| `ConfigStatus` | `ConfigTypes.hpp` | 操作结果（`Ok` / 错误码 + 消息） |

## 使用

### 内置实现

```cpp
#include <bbcore/config/ConfigParserFactory.hpp>

auto parser = bbcore::config::ConfigParserFactory::create(
    bbcore::config::ConfigType::Json);
parser.parseString(R"({"port": 8080})");
int port = parser.getOr<int>("port", 0);
```

INI 与 TOML 实现零依赖、始终内置：

```cpp
auto parser = bbcore::config::ConfigParserFactory::create(
    bbcore::config::ConfigType::Ini);
parser.parseString("[server]\nport = 8080\n");
int port = parser.getOr<int>("server.port", 0);

auto toml = bbcore::config::ConfigParserFactory::create(
    bbcore::config::ConfigType::Toml);
toml.parseString("port = 8080\n");
```

### 热重载与 CLI 绑定

```cpp
#include <bbcore/config/ConfigFile.hpp>
#include <bbcore/config/ConfigCli.hpp>

auto opened = bbcore::config::ConfigFile::open("app.toml", bbcore::config::ConfigType::Toml);
bbcore::config::ConfigFile file = std::move(opened.value());

bbcore::CommandParser cli("app");
cli.addArgument<int>("--port").defaultValue(8080).configKey("port");
bbcore::config::bindConfig(cli, file.parser());   // CLI > env > config > 默认值

auto before = cli.parseArgs(args);                // 读取配置值
auto reloaded = file.reloadIfChanged();           // Ok(true) 已重载 / Ok(false) 未变化 / Err 保留旧配置
auto after = cli.parseArgs(args);                 // 自动看到新配置
```

- `reloadIfChanged()` 就地替换后端，因此 `file.parser()` 返回的引用以及 `bindConfig` 建立的绑定在重载后仍然有效；`ConfigFile` 需单线程轮询（不要把 reload 与另一线程的读取并发）。
- `bindConfig` / `makeConfigLookup` 只接受左值 `ConfigParser`（右值重载 `= delete`），避免捕获临时对象产生悬空引用。
- `configKey` 支持标量，也支持把 TOML/INI 数组绑定到 `std::vector<T>` 选项（数组会按逗号拼接后交给 `CommandValue`）；key 不存在时回退默认值，类型不匹配等错误会作为解析错误返回。
- TOML 的数组表（`[[products]]`）通过路径访问时定位到最后一个元素（如 `products.details.color`）；整个数组表不能当标量读取。无符号整数只接受 `0..INT64_MAX`，因为 TOML 1.0 整数为有符号 64 位。

### 自定义实现

```cpp
#include <bbcore/config/ConfigParserFactory.hpp>

class MyConfig : public bbcore::config::IConfig {
    // 实现 8 个纯虚方法
};

BB_CONFIG_REGISTER("myformat", MyConfig)

auto parser = bbcore::config::ConfigParserFactory::create("myformat");
```

### 结构体解析

```cpp
struct ServerConfig {
    std::string host;
    int port;
    bool tls;
};

BB_CONFIG_SERDE(ServerConfig, host, port, BB_OPT(tls))

auto cfg = parser.get<ServerConfig>("server");
parser.set<ServerConfig>("server", cfg);
```

字段默认必选，`BB_OPT(x)` 标记可选；最多 32 个字段。

## 文件结构

```
config/
├── ConfigTypes.hpp          枚举 + ConfigStatus
├── ConfigValue.hpp          ConfigValue<T> 特化
├── IConfig.hpp              配置接口
├── ConfigRegistry.hpp       注册表 + 注册宏
├── ConfigParserFactory.hpp  对外入口
├── ConfigFile.hpp           配置文件热重载
├── ConfigCli.hpp            CLI 回退绑定
├── ConfigSerde.hpp          结构体注册
└── detail/
    ├── ConfigParser.hpp     内部 facade
    ├── KeyPath.hpp          点路径分割
    ├── JsonConfig.hpp       jsoncpp 实现
    ├── YamlConfig.hpp       yaml-cpp 实现
    ├── IniConfig.hpp        内置 INI 实现
    ├── TomlConfig.hpp       内置 TOML 实现
    └── FileIo.hpp           UTF-8 路径文件读写（Windows 走宽字符 API）
```
