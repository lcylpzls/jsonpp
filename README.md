# json++

[![CI](https://github.com/lcylpzls/jsonpp/actions/workflows/ci.yml/badge.svg)](https://github.com/lcylpzls/jsonpp/actions/workflows/ci.yml)

基于 [yyjson](https://github.com/ibireme/yyjson) 的 C++ 封装：**只做封装，不重写**。

- `src/yyjson.c` / `src/yyjson.h`：**上游原版，逐字节未改动**（SHA256 与上游一致）
- `src/jsonpp.hh`：新增的 C++ 封装，约 780 行单头文件
- `main.cc`：示例与自检程序
- `tests/`：GoogleTest 单元测试（5 个套件、54 个用例）

## 封装提供了什么

| 能力 | 说明 |
| --- | --- |
| RAII | `Document` / `MutDocument` 自动释放，不再手动 `free` |
| 错误处理 | 返回 `std::expected`，不抛异常、不传输出参数 |
| 视图 | `Value` / `MutValue` 提供 `Get` / `At` / `AsInt` / `Is*` |
| 范围 for | `ArrayView` / `ObjectView` 可直接遍历 |
| 指针与补丁 | `GetPointer` / `SetPointer` / `ApplyPatch` / `ApplyMergePatch` |
| 容器互操作 | `ReadAs<T>` / `ToVector<T>` / `ToMap<T>` / `ToOptional<T>` |
| 格式化 | `std::format("{}", value)` |

底层能力不受限制：需要精细控制时可直接调用 `yyjson_*` 接口。

## 要求

| 项 | 要求 |
| --- | --- |
| C++ 标准 | **C++20 或以上**（C++23 用 `std::expected`，C++20 用头文件内的等价实现） |
| C 标准 | C89 或以上（编译 `yyjson.c`） |
| 依赖 | 无第三方库 |

## 使用方式

把 `src/jsonpp.hh` 复制到你的工程，包含即可：

```cpp
#include "jsonpp.hh"

auto doc = jsonpp::Parse(R"({"name":"Harry","age":17})");
if (!doc) {
  std::printf("解析失败：%s\n", doc.error().message.c_str());
  return 1;
}

jsonpp::Value root = doc->Root();
std::string name(root["name"].AsString());
int age = static_cast<int>(root["age"].AsInt());

auto text = jsonpp::Write(*doc);
```

构建可变文档：

```cpp
jsonpp::MutDocument doc;
jsonpp::MutValue obj = doc.Object();
doc.SetRoot(obj);

doc.Add(obj, "id", doc.Int(7));
doc.Add(obj, "name", doc.String("widget"));

jsonpp::MutValue list = doc.Array();
doc.Append(list, doc.Int(1));
doc.Append(list, doc.Int(2));
doc.Add(obj, "items", list);

auto text = jsonpp::Write(doc);  // {"id":7,"name":"widget","items":[1,2]}
```

遍历：

```cpp
for (jsonpp::Value item : root["items"].AsArray()) {
  std::printf("%lld\n", static_cast<long long>(item.AsInt()));
}

for (auto entry : root.AsObject()) {
  // entry.key 是 std::string_view，entry.val 是 Value
}
```

## 测试

测试针对**我们自己的封装代码**（类型判定、取值、视图遍历、键生命周期、
指针与补丁、容器互操作、序列化往返），不重复验证 yyjson 的解析算法。

| 套件 | 覆盖内容 |
| --- | --- |
| `parse_test` | 合法/非法输入、错误位置、Unicode 转义、就地解析的填充契约 |
| `value_test` | 类型判定、取值、缺键与越界、数组/对象遍历、相等比较 |
| `mutable_test` | 构建文档、嵌套、空串、200 个动态键的生命周期、移动语义 |
| `pointer_patch_test` | JSON Pointer 读写、RFC 6902 补丁、RFC 7386 合并补丁 |
| `interop_test` | `ReadAs` / `ToVector` / `ToMap` / `ToOptional`、格式化、往返一致 |

```sh
ctest --test-dir build --output-on-failure
```

CI 另外跑 ASan + UBSan（Clang，Linux）；`-DJSONPP_BUILD_TESTS=OFF` 可关闭测试构建。

## 编译方式

### CMake（推荐）

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

CMake 会自动把 `yyjson.c` 交给 C 编译器、其余交给 C++ 编译器，
并生成静态库 `jsonpp` 与示例程序 `jsonpp_demo`（`-DJSONPP_BUILD_DEMO=OFF` 可关闭示例）。

安装到指定前缀后，下游可以直接 `find_package`：

```sh
cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/path/to/prefix -DJSONPP_BUILD_DEMO=OFF
cmake --build build
cmake --install build
```

```cmake
find_package(jsonpp REQUIRED)
target_link_libraries(app PRIVATE jsonpp::jsonpp)
```

作为子目录使用时也可以直接 `add_subdirectory(jsonpp)` 后链接 `jsonpp::jsonpp`。

### 手工两步编译

不用 CMake 时必须是**两步**：`yyjson.c` 按 C 编译，其余按 C++ 编译。

#### GCC（Linux、MinGW）

```sh
gcc -O2 -c src/yyjson.c -o yyjson.o
g++ -std=c++20 -O2 -I src main.cc yyjson.o -o jsonpp_demo
```

#### Clang

```sh
clang -O2 -c src/yyjson.c -o yyjson.o
clang++ -std=c++20 -O2 -I src main.cc yyjson.o -o jsonpp_demo
```

#### MSVC

```bat
cl /nologo /utf-8 /O2 /c src\yyjson.c /Foyyjson.obj
cl /nologo /utf-8 /std:c++20 /EHsc /O2 /I src main.cc yyjson.obj /Fe:jsonpp_demo.exe
```

> `yyjson.c` 含中文注释，MSVC 必须加 `/utf-8`，否则会按本地代码页解析而报错。

#### 为什么不能真的写一行

`g++ main.cc src/yyjson.c` 也能编过，但 `g++` 驱动会把 `.c` **当作 C++ 编译**；
Clang 对此会给出 deprecated 警告，且 `-std=c++20` 与 C 文件冲突时报错。
两步编译是唯一在三家编译器上行为一致、且保证 yyjson 按原版 C 编译的方式。

## 运行自检

```sh
./jsonpp_demo
# 全部通过
```

`main.cc` 覆盖：解析与访问、范围 for、序列化、可变文档构造、JSON Pointer、
RFC 6902 补丁、`vector` / `map` 互操作、`std::format`。

## 目录结构

```
json++/
├── src/
│   ├── jsonpp.hh     # C++ 封装（新增）
│   ├── yyjson.c      # 上游实现（未改动）
│   └── yyjson.h      # 上游头文件（未改动）
├── main.cc           # 示例与自检
├── LICENSE
└── README.md
```

## 与上游的关系

- 上游：yyjson（MIT），解析、序列化、DOM、指针、补丁全部由它实现
- 本项目只新增了 `src/jsonpp.hh` 与 `main.cc`，**没有修改 yyjson 的任何一行**
  （`src/yyjson.c` 与 `src/yyjson.h` 的 SHA256 与上游仓库一致）
- 跟版方式：用新版 `yyjson.c` / `yyjson.h` 直接覆盖 `src/` 下同名文件即可；
  封装层只依赖 yyjson 的公开 API 与公开结构体，不依赖内部实现细节

## 性能

封装层全部是 inline 的薄包装，不引入额外分配与拷贝。
实测（11 MB JSON，GCC 16.2 `-O2`）：解析、序列化、遍历的耗时与直接调用 yyjson 的差异在测量噪声内（±2%）。

## 许可证

MIT，见 [LICENSE](LICENSE)。
上游 yyjson 的版权归 YaoYuan 所有，本项目保留其许可证原文。
