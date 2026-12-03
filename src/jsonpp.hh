// json++ —— 基于 yyjson 的 C++ 封装（单头文件，仅此一个 .hh）
//
// 设计目标：只做 C++ 侧的封装，不重写 yyjson。
//   * RAII：Document / MutDocument 自动释放，无需手动 free
//   * 视图：Value / MutValue 不持有所有权，提供自然的访问接口
//   * 错误：返回 std::expected，不抛异常
//   * 遍历：ArrayView / ObjectView 支持范围 for
//
// 编译方式：本头文件 + 同目录的 yyjson.c（作为 C 编译后链接）
//   g++ -std=c++23 main.cc yyjson.c -I src -o app
// 需要 C++23（使用 std::expected）。

#ifndef JSONPP_HH_
#define JSONPP_HH_

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <format>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "yyjson.h"

// C++23 起有 std::expected；C++20 用下面的最小替代。
// 注意：特性宏要先把头文件包含进来才存在，不能先判断再包含。
#if (defined(__cplusplus) && __cplusplus >= 202302L) || \
    (defined(_MSVC_LANG) && _MSVC_LANG >= 202302L)
#if defined(__has_include)
#if __has_include(<expected>)
#include <expected>
#endif
#endif
#endif

#if defined(__cpp_lib_expected) && __cpp_lib_expected >= 202202L
#define JSONPP_HAS_STD_EXPECTED 1
#else
#define JSONPP_HAS_STD_EXPECTED 0
#endif

namespace jsonpp {

#if JSONPP_HAS_STD_EXPECTED

template <class T, class E>
using Expected = std::expected<T, E>;
template <class E>
using unexpected = std::unexpected<E>;

#else

/// C++20 下的失败包装，用法与 `std::unexpected` 一致。
template <class E>
struct unexpected {
  E error;
  explicit unexpected(E e) : error(std::move(e)) {}
};
template <class E>
unexpected(E) -> unexpected<E>;

/// C++20 下的最小 `std::expected` 替代：只提供本库用到的接口，不抛异常。
template <class T, class E>
class Expected {
 public:
  Expected(T value) : value_(std::move(value)) {}
  Expected(unexpected<E> fail) : error_(std::move(fail.error)) {}

  [[nodiscard]] bool has_value() const { return value_.has_value(); }
  explicit operator bool() const { return has_value(); }
  T& operator*() { return *value_; }
  const T& operator*() const { return *value_; }
  T* operator->() { return &*value_; }
  const T* operator->() const { return &*value_; }
  E& error() { return error_; }
  const E& error() const { return error_; }

 private:
  std::optional<T> value_;
  E error_{};
};

#endif  // JSONPP_HAS_STD_EXPECTED

using ReadFlag = yyjson_read_flag;
using WriteFlag = yyjson_write_flag;

/// 解析失败信息。
struct ReadError {
  int code = 0;          ///< 错误码，对应 yyjson_read_code
  std::size_t position = 0;  ///< 出错字节位置
  std::string message;   ///< 错误描述（来自 yyjson，英文）
};

/// 序列化失败信息。
struct WriteError {
  int code = 0;
  std::string message;
};

/// 补丁失败信息。
struct PatchError {
  int code = 0;
  std::size_t index = 0;  ///< 出错的操作下标
  std::string message;
};

class ArrayView;
class ObjectView;

/// 只读值视图：不持有所有权，生命周期跟随所属 Document。
class Value {
 public:
  Value() = default;
  explicit Value(const yyjson_val* val) : val_(val) {}

  [[nodiscard]] bool IsValid() const { return val_ != nullptr; }
  explicit operator bool() const { return IsValid(); }
  [[nodiscard]] const yyjson_val* raw() const { return val_; }

  [[nodiscard]] bool IsNull() const {
    return val_ != nullptr && yyjson_is_null(val_);
  }
  [[nodiscard]] bool IsBool() const {
    return val_ != nullptr && yyjson_is_bool(val_);
  }
  [[nodiscard]] bool IsUint() const {
    return val_ != nullptr && yyjson_is_uint(val_);
  }
  [[nodiscard]] bool IsSint() const {
    return val_ != nullptr && yyjson_is_sint(val_);
  }
  [[nodiscard]] bool IsInt() const {
    return val_ != nullptr && yyjson_is_int(val_);
  }
  [[nodiscard]] bool IsReal() const {
    return val_ != nullptr && yyjson_is_real(val_);
  }
  [[nodiscard]] bool IsNumber() const {
    return val_ != nullptr && yyjson_is_num(val_);
  }
  [[nodiscard]] bool IsString() const {
    return val_ != nullptr && yyjson_is_str(val_);
  }
  [[nodiscard]] bool IsArray() const {
    return val_ != nullptr && yyjson_is_arr(val_);
  }
  [[nodiscard]] bool IsObject() const {
    return val_ != nullptr && yyjson_is_obj(val_);
  }

  [[nodiscard]] std::int64_t AsInt() const {
    return val_ != nullptr ? yyjson_get_sint(val_) : 0;
  }
  [[nodiscard]] std::uint64_t AsUint() const {
    return val_ != nullptr ? yyjson_get_uint(val_) : 0;
  }
  [[nodiscard]] double AsDouble() const {
    return val_ != nullptr ? yyjson_get_num(val_) : 0.0;
  }
  [[nodiscard]] bool AsBool() const {
    return val_ != nullptr && yyjson_get_bool(val_);
  }
  [[nodiscard]] std::string_view AsString() const {
    if (val_ == nullptr) return {};
    const char* s = yyjson_get_str(val_);
    return s != nullptr ? std::string_view(s, yyjson_get_len(val_))
                        : std::string_view();
  }
  /// 数组元素数、对象成员数、字符串字节数；其它类型返回 0。
  [[nodiscard]] std::size_t Size() const {
    if (val_ == nullptr) return 0;
    if (yyjson_is_arr(val_) || yyjson_is_obj(val_) || yyjson_is_str(val_)) {
      return yyjson_get_len(val_);
    }
    return 0;
  }

  /// 对象取键；不存在或类型不符返回无效视图。
  [[nodiscard]] Value Get(std::string_view key) const {
    if (!IsObject()) return Value();
    return Value(yyjson_obj_getn(val_, key.data(), key.size()));
  }
  /// 同 Get()，便于用下标语法取成员。
  [[nodiscard]] Value operator[](std::string_view key) const {
    return Get(key);
  }
  /// 数组按下标取；越界返回无效视图。
  [[nodiscard]] Value At(std::size_t idx) const {
    if (!IsArray()) return Value();
    return Value(yyjson_arr_get(val_, idx));
  }

  /// 深比较；两侧都无效时视为相等。
  [[nodiscard]] bool operator==(const Value& other) const {
    if (val_ == nullptr || other.val_ == nullptr) return val_ == other.val_;
    return yyjson_equals(val_, other.val_);
  }
  [[nodiscard]] bool operator!=(const Value& other) const {
    return !(*this == other);
  }

  [[nodiscard]] ArrayView AsArray() const;
  [[nodiscard]] ObjectView AsObject() const;

 private:
  const yyjson_val* val_ = nullptr;
};

/// 只读文档：RAII 持有 yyjson_doc。
class Document {
 public:
  Document() = default;
  Document(const Document&) = delete;
  Document& operator=(const Document&) = delete;
  Document(Document&& other) noexcept
      : doc_(std::exchange(other.doc_, nullptr)) {}
  Document& operator=(Document&& other) noexcept {
    if (this != &other) {
      yyjson_doc_free(doc_);
      doc_ = std::exchange(other.doc_, nullptr);
    }
    return *this;
  }
  ~Document() { yyjson_doc_free(doc_); }

  [[nodiscard]] bool valid() const { return doc_ != nullptr; }
  explicit operator bool() const { return valid(); }
  [[nodiscard]] const yyjson_doc* raw() const { return doc_; }
  [[nodiscard]] Value Root() const {
    return Value(yyjson_doc_get_root(doc_));
  }
  /// 解析时读取的字节数。
  [[nodiscard]] std::size_t ReadSize() const {
    return doc_ != nullptr ? yyjson_doc_get_read_size(doc_) : 0;
  }
  /// 文档中的值总数（含容器本身）。
  [[nodiscard]] std::size_t ValueCount() const {
    return doc_ != nullptr ? yyjson_doc_get_val_count(doc_) : 0;
  }

 private:
  friend Expected<Document, ReadError> Parse(std::string_view,
                                                  ReadFlag, const yyjson_alc*);
  friend Expected<Document, ReadError> ParseInSitu(std::span<char>,
                                                        ReadFlag,
                                                        const yyjson_alc*);
  explicit Document(yyjson_doc* doc) : doc_(doc) {}
  yyjson_doc* doc_ = nullptr;
};
/// 解析 JSON 文本；`alc` 为空时使用默认分配器。
/// 契约：不修改输入缓冲区。
inline Expected<Document, ReadError> Parse(std::string_view json,
                                                ReadFlag flags,
                                                const yyjson_alc* alc) {
  yyjson_read_err err{};
  // yyjson 的形参是 char*（为就地解析预留）；此处不开就地解析标志，
  // 库不会写缓冲区，const_cast 仅为类型适配。
  yyjson_doc* doc = yyjson_read_opts(const_cast<char*>(json.data()),
                                     json.size(), flags, alc, &err);
  if (doc == nullptr) {
    return unexpected(ReadError{
        static_cast<int>(err.code), err.pos, err.msg != nullptr ? err.msg : ""});
  }
  return Document(doc);
}

/// 解析 JSON 文本（默认分配器）。
inline Expected<Document, ReadError> Parse(
    std::string_view json, ReadFlag flags = YYJSON_READ_NOFLAG) {
  return Parse(json, flags, nullptr);
}

/// 就地解析：字符串直接指向输入缓冲区，不复制。
///
/// 契约（来自 yyjson 的硬性要求）：
///   1. `json` 之后必须还有至少 `YYJSON_PADDING_SIZE`（4）字节的**可写**空间，
///      解析器会越过 `json.size()` 读写这段填充；只给它恰好大小的缓冲区是越界。
///   2. 解析后缓冲区内容会被改写，且必须比返回的文档活得久。
///
/// 无法自行补填充的场景请改用 `ParseInSitu(std::string&)` 重载，
/// 它会在解析前补足填充、解析后恢复原长度。
inline Expected<Document, ReadError> ParseInSitu(std::span<char> json,
                                                      ReadFlag flags,
                                                      const yyjson_alc* alc) {
  yyjson_read_err err{};
  yyjson_doc* doc = yyjson_read_opts(json.data(), json.size(),
                                     flags | YYJSON_READ_INSITU, alc, &err);
  if (doc == nullptr) {
    return unexpected(ReadError{
        static_cast<int>(err.code), err.pos, err.msg != nullptr ? err.msg : ""});
  }
  return Document(doc);
}

inline Expected<Document, ReadError> ParseInSitu(
    std::span<char> json, ReadFlag flags = YYJSON_READ_NOFLAG) {
  return ParseInSitu(json, flags, nullptr);
}

/// 就地解析 `std::string`：自动补足 yyjson 要求的尾部填充。
/// 解析后字符串内容已被改写（字符串字面量位置变成 '\0'），长度恢复原值；
/// 返回的文档内部指针指向该字符串的缓冲区，因此字符串必须比文档活得久，
/// 期间不得再修改它。
inline Expected<Document, ReadError> ParseInSitu(
    std::string& json, ReadFlag flags = YYJSON_READ_NOFLAG) {
  const std::size_t original_size = json.size();
  json.resize(original_size + YYJSON_PADDING_SIZE, '\0');
  auto result = ParseInSitu(
      std::span<char>(json.data(), original_size), flags, nullptr);
  json.resize(original_size);
  return result;
}

/// 只读数组视图：支持范围 for、下标与长度查询。
class ArrayView {
 public:
  class Iter {
   public:
    Iter() = default;
    explicit Iter(const yyjson_val* arr) {
      if (arr == nullptr) return;
      if (!yyjson_arr_iter_init(arr, &iter_)) return;
      cur_ = yyjson_arr_iter_next(&iter_);
    }
    [[nodiscard]] Value operator*() const { return Value(cur_); }
    Iter& operator++() {
      cur_ = yyjson_arr_iter_next(&iter_);
      return *this;
    }
    Iter operator++(int) {
      Iter tmp = *this;
      ++(*this);
      return tmp;
    }
    friend bool operator==(const Iter& a, const Iter& b) {
      return a.cur_ == b.cur_;
    }
    friend bool operator!=(const Iter& a, const Iter& b) {
      return a.cur_ != b.cur_;
    }

   private:
    yyjson_arr_iter iter_{};
    const yyjson_val* cur_ = nullptr;
  };

  ArrayView() = default;
  explicit ArrayView(const yyjson_val* arr) : arr_(arr) {}

  [[nodiscard]] bool valid() const {
    return arr_ != nullptr && yyjson_is_arr(arr_);
  }
  explicit operator bool() const { return valid(); }
  [[nodiscard]] std::size_t size() const {
    return valid() ? yyjson_arr_size(arr_) : 0;
  }
  [[nodiscard]] bool empty() const { return size() == 0; }
  [[nodiscard]] Value operator[](std::size_t idx) const {
    return Value(valid() ? yyjson_arr_get(arr_, idx) : nullptr);
  }
  [[nodiscard]] Iter begin() const { return Iter(valid() ? arr_ : nullptr); }
  [[nodiscard]] Iter end() const { return Iter(nullptr); }

 private:
  const yyjson_val* arr_ = nullptr;
};

/// 只读对象视图：支持范围 for、按键取值与长度查询。
class ObjectView {
 public:
  struct Entry {
    std::string_view key;
    Value val;
  };

  class Iter {
   public:
    Iter() = default;
    explicit Iter(const yyjson_val* obj) {
      if (obj == nullptr) return;
      if (!yyjson_obj_iter_init(obj, &iter_)) return;
      key_ = yyjson_obj_iter_next(&iter_);
    }
    [[nodiscard]] Entry operator*() const {
      const char* k = yyjson_get_str(key_);
      std::string_view key = k != nullptr
                                 ? std::string_view(k, yyjson_get_len(key_))
                                 : std::string_view();
      return Entry{key, Value(yyjson_obj_iter_get_val(key_))};
    }
    Iter& operator++() {
      key_ = yyjson_obj_iter_next(&iter_);
      return *this;
    }
    Iter operator++(int) {
      Iter tmp = *this;
      ++(*this);
      return tmp;
    }
    friend bool operator==(const Iter& a, const Iter& b) {
      return a.key_ == b.key_;
    }
    friend bool operator!=(const Iter& a, const Iter& b) {
      return a.key_ != b.key_;
    }

   private:
    yyjson_obj_iter iter_{};
    yyjson_val* key_ = nullptr;
  };

  ObjectView() = default;
  explicit ObjectView(const yyjson_val* obj) : obj_(obj) {}

  [[nodiscard]] bool valid() const {
    return obj_ != nullptr && yyjson_is_obj(obj_);
  }
  explicit operator bool() const { return valid(); }
  [[nodiscard]] std::size_t size() const {
    return valid() ? yyjson_obj_size(obj_) : 0;
  }
  [[nodiscard]] bool empty() const { return size() == 0; }
  [[nodiscard]] Value operator[](std::string_view key) const {
    if (!valid()) return Value();
    return Value(yyjson_obj_getn(obj_, key.data(), key.size()));
  }
  [[nodiscard]] bool contains(std::string_view key) const {
    return static_cast<bool>(operator[](key));
  }
  [[nodiscard]] Iter begin() const { return Iter(valid() ? obj_ : nullptr); }
  [[nodiscard]] Iter end() const { return Iter(nullptr); }

 private:
  const yyjson_val* obj_ = nullptr;
};

inline ArrayView Value::AsArray() const { return ArrayView(val_); }
inline ObjectView Value::AsObject() const { return ObjectView(val_); }
/// 把文档序列化为 JSON 文本。
inline Expected<std::string, WriteError> Write(
    const Document& doc, WriteFlag flags = YYJSON_WRITE_NOFLAG) {
  if (!doc.valid()) {
    return unexpected(WriteError{0, "文档为空"});
  }
  yyjson_write_err err{};
  std::size_t len = 0;
  char* out = yyjson_write_opts(doc.raw(), flags, nullptr, &len, &err);
  if (out == nullptr) {
    return unexpected(WriteError{
        static_cast<int>(err.code), err.msg != nullptr ? err.msg : ""});
  }
  std::string result(out, len);
  std::free(out);
  return result;
}

/// 把单个值序列化为 JSON 文本。
inline Expected<std::string, WriteError> Write(
    Value val, WriteFlag flags = YYJSON_WRITE_NOFLAG) {
  if (!val.IsValid()) {
    return unexpected(WriteError{0, "值为空"});
  }
  yyjson_write_err err{};
  std::size_t len = 0;
  char* out = yyjson_val_write_opts(val.raw(), flags, nullptr, &len, &err);
  if (out == nullptr) {
    return unexpected(WriteError{
        static_cast<int>(err.code), err.msg != nullptr ? err.msg : ""});
  }
  std::string result(out, len);
  std::free(out);
  return result;
}

/// 按 JSON Pointer（RFC 6901）取只读值；无法解析时返回无效视图。
inline Value GetPointer(Value val, std::string_view ptr) {
  if (!val.IsValid()) return Value();
  return Value(yyjson_ptr_getn(val.raw(), ptr.data(), ptr.size()));
}

inline Value GetPointer(const Document& doc, std::string_view ptr) {
  return GetPointer(doc.Root(), ptr);
}

/// 可变值视图：不持有内存，随所属 MutDocument 一起失效。
class MutValue {
 public:
  MutValue() = default;
  explicit MutValue(yyjson_mut_val* val) : val_(val) {}

  [[nodiscard]] bool IsValid() const { return val_ != nullptr; }
  explicit operator bool() const { return IsValid(); }
  [[nodiscard]] yyjson_mut_val* raw() const { return val_; }

  [[nodiscard]] bool IsNull() const {
    return val_ != nullptr && yyjson_mut_is_null(val_);
  }
  [[nodiscard]] bool IsBool() const {
    return val_ != nullptr && yyjson_mut_is_bool(val_);
  }
  [[nodiscard]] bool IsUint() const {
    return val_ != nullptr && yyjson_mut_is_uint(val_);
  }
  [[nodiscard]] bool IsSint() const {
    return val_ != nullptr && yyjson_mut_is_sint(val_);
  }
  [[nodiscard]] bool IsInt() const {
    return val_ != nullptr && yyjson_mut_is_int(val_);
  }
  [[nodiscard]] bool IsReal() const {
    return val_ != nullptr && yyjson_mut_is_real(val_);
  }
  [[nodiscard]] bool IsNumber() const {
    return val_ != nullptr && yyjson_mut_is_num(val_);
  }
  [[nodiscard]] bool IsString() const {
    return val_ != nullptr && yyjson_mut_is_str(val_);
  }
  [[nodiscard]] bool IsArray() const {
    return val_ != nullptr && yyjson_mut_is_arr(val_);
  }
  [[nodiscard]] bool IsObject() const {
    return val_ != nullptr && yyjson_mut_is_obj(val_);
  }

  [[nodiscard]] std::int64_t AsInt() const {
    return val_ != nullptr ? yyjson_mut_get_sint(val_) : 0;
  }
  [[nodiscard]] std::uint64_t AsUint() const {
    return val_ != nullptr ? yyjson_mut_get_uint(val_) : 0;
  }
  [[nodiscard]] double AsDouble() const {
    return val_ != nullptr ? yyjson_mut_get_num(val_) : 0.0;
  }
  [[nodiscard]] bool AsBool() const {
    return val_ != nullptr && yyjson_mut_get_bool(val_);
  }
  [[nodiscard]] std::string_view AsString() const {
    if (val_ == nullptr) return {};
    const char* s = yyjson_mut_get_str(val_);
    return s != nullptr ? std::string_view(s, yyjson_mut_get_len(val_))
                        : std::string_view();
  }
  [[nodiscard]] std::size_t Size() const {
    if (val_ == nullptr) return 0;
    if (yyjson_mut_is_arr(val_) || yyjson_mut_is_obj(val_)) {
      return yyjson_mut_get_len(val_);
    }
    return 0;
  }

  [[nodiscard]] MutValue Get(std::string_view key) const {
    if (!IsObject()) return MutValue();
    return MutValue(yyjson_mut_obj_getn(val_, key.data(), key.size()));
  }
  [[nodiscard]] MutValue operator[](std::string_view key) const {
    return Get(key);
  }
  [[nodiscard]] MutValue At(std::size_t idx) const {
    if (!IsArray()) return MutValue();
    return MutValue(yyjson_mut_arr_get(val_, idx));
  }

  [[nodiscard]] bool operator==(const MutValue& other) const {
    if (val_ == nullptr || other.val_ == nullptr) return val_ == other.val_;
    return yyjson_mut_equals(val_, other.val_);
  }
  [[nodiscard]] bool operator!=(const MutValue& other) const {
    return !(*this == other);
  }

 private:
  yyjson_mut_val* val_ = nullptr;
};
/// 可变文档：RAII 持有 yyjson_mut_doc，并保管对象键的生命周期。
class MutDocument {
 public:
  MutDocument() : doc_(yyjson_mut_doc_new(nullptr)) {}
  MutDocument(const MutDocument&) = delete;
  MutDocument& operator=(const MutDocument&) = delete;
  MutDocument(MutDocument&& other) noexcept
      : doc_(std::exchange(other.doc_, nullptr)),
        keys_(std::move(other.keys_)) {}
  MutDocument& operator=(MutDocument&& other) noexcept {
    if (this != &other) {
      yyjson_mut_doc_free(doc_);
      doc_ = std::exchange(other.doc_, nullptr);
      keys_ = std::move(other.keys_);
    }
    return *this;
  }
  ~MutDocument() { yyjson_mut_doc_free(doc_); }

  [[nodiscard]] bool valid() const { return doc_ != nullptr; }
  explicit operator bool() const { return valid(); }
  [[nodiscard]] yyjson_mut_doc* raw() const { return doc_; }

  [[nodiscard]] MutValue Null() { return MutValue(yyjson_mut_null(doc_)); }
  [[nodiscard]] MutValue Bool(bool b) {
    return MutValue(yyjson_mut_bool(doc_, b));
  }
  [[nodiscard]] MutValue Int(std::int64_t v) {
    return MutValue(yyjson_mut_sint(doc_, v));
  }
  [[nodiscard]] MutValue Uint(std::uint64_t v) {
    return MutValue(yyjson_mut_uint(doc_, v));
  }
  [[nodiscard]] MutValue Real(double v) {
    return MutValue(yyjson_mut_real(doc_, v));
  }
  [[nodiscard]] MutValue String(std::string_view s) {
    // 空 string_view 的 data() 可能是 nullptr，yyjson 会据此判为非法输入；
    // 空串是合法 JSON 值，这里显式给一个非空指针。
    const char* data = s.empty() ? "" : s.data();
    return MutValue(yyjson_mut_strncpy(doc_, data, s.size()));
  }
  [[nodiscard]] MutValue Object() { return MutValue(yyjson_mut_obj(doc_)); }
  [[nodiscard]] MutValue Array() { return MutValue(yyjson_mut_arr(doc_)); }

  /// 往对象里加成员。yyjson 不复制键，这里由 keys_ 保管，
  /// 因此键的生命周期不短于文档。
  bool Add(MutValue obj, std::string_view key, MutValue val) {
    if (!obj.IsValid() || !val.IsValid()) return false;
    keys_.emplace_back(key);
    return yyjson_mut_obj_add_val(doc_, obj.raw(), keys_.back().c_str(),
                                  val.raw());
  }
  /// 往数组尾部追加。
  bool Append(MutValue arr, MutValue val) {
    if (!arr.IsValid() || !val.IsValid()) return false;
    return yyjson_mut_arr_add_val(arr.raw(), val.raw());
  }

  void SetRoot(MutValue v) { yyjson_mut_doc_set_root(doc_, v.raw()); }
  [[nodiscard]] MutValue Root() const {
    return MutValue(yyjson_mut_doc_get_root(doc_));
  }

 private:
  // deque 而非 vector：push_back 不移动已有元素，已交给 yyjson 的键指针始终有效。
  yyjson_mut_doc* doc_ = nullptr;
  std::deque<std::string> keys_;
};

/// 把可变文档序列化为 JSON 文本。
inline Expected<std::string, WriteError> Write(
    const MutDocument& doc, WriteFlag flags = YYJSON_WRITE_NOFLAG) {
  if (!doc.valid()) {
    return unexpected(WriteError{0, "文档为空"});
  }
  yyjson_write_err err{};
  std::size_t len = 0;
  char* out = yyjson_mut_write_opts(doc.raw(), flags, nullptr, &len, &err);
  if (out == nullptr) {
    return unexpected(WriteError{
        static_cast<int>(err.code), err.msg != nullptr ? err.msg : ""});
  }
  std::string result(out, len);
  std::free(out);
  return result;
}

/// 在可变文档上按 JSON Pointer 写入；目标不存在时会被创建。
inline bool SetPointer(MutDocument& doc, std::string_view ptr, MutValue val) {
  if (!doc.valid() || !val.IsValid()) return false;
  MutValue root = doc.Root();
  if (!root.IsValid()) return false;
  return yyjson_mut_ptr_setn(root.raw(), ptr.data(), ptr.size(),
                             val.raw(), doc.raw());
}

/// 应用 RFC 6902 补丁，返回补丁后的新值（由 `doc` 持有）。
inline Expected<MutValue, PatchError> ApplyPatch(
    MutDocument& doc, Value orig, Value patch) {
  if (!doc.valid() || !orig.IsValid() || !patch.IsValid()) {
    return unexpected(PatchError{0, 0, "参数为空"});
  }
  yyjson_patch_err err{};
  yyjson_mut_val* out =
      yyjson_patch(doc.raw(), orig.raw(), patch.raw(), &err);
  if (out == nullptr) {
    return unexpected(PatchError{static_cast<int>(err.code), err.idx,
                                      err.msg != nullptr ? err.msg : ""});
  }
  return MutValue(out);
}

/// 应用 RFC 7386 合并补丁（`null` 表示删除成员）。
inline MutValue ApplyMergePatch(MutDocument& doc, Value orig, Value patch) {
  if (!doc.valid() || !orig.IsValid() || !patch.IsValid()) return MutValue();
  return MutValue(yyjson_merge_patch(doc.raw(), orig.raw(), patch.raw()));
}
/// 把值读成指定的 C++ 标量类型；类型不符或越界时返回 false，`out` 不变。
template <class T>
[[nodiscard]] bool ReadAs(Value val, T& out) {
  if (!val.IsValid()) return false;
  if constexpr (std::is_same_v<T, bool>) {
    if (!val.IsBool()) return false;
    out = val.AsBool();
    return true;
  } else if constexpr (std::is_same_v<T, std::string>) {
    if (!val.IsString()) return false;
    out.assign(val.AsString());
    return true;
  } else if constexpr (std::is_same_v<T, std::string_view>) {
    if (!val.IsString()) return false;
    out = val.AsString();
    return true;
  } else if constexpr (std::is_floating_point_v<T>) {
    if (!val.IsNumber()) return false;
    out = static_cast<T>(val.AsDouble());
    return true;
  } else if constexpr (std::is_integral_v<T>) {
    // 整数要求无损：符号与取值范围都要对得上。
    if (val.IsUint()) {
      const std::uint64_t v = val.AsUint();
      if (v > static_cast<std::uint64_t>(std::numeric_limits<T>::max())) {
        return false;
      }
      out = static_cast<T>(v);
      return true;
    }
    if (val.IsSint()) {
      const std::int64_t v = val.AsInt();
      if (v < static_cast<std::int64_t>(std::numeric_limits<T>::min()) ||
          v > static_cast<std::int64_t>(std::numeric_limits<T>::max())) {
        return false;
      }
      out = static_cast<T>(v);
      return true;
    }
    return false;
  } else {
    static_assert(sizeof(T) == 0, "ReadAs 不支持该类型");
    return false;
  }
}

/// 把 JSON 数组读成 `std::vector<T>`；不是数组或任一元素失败时返回 false。
template <class T>
[[nodiscard]] bool ToVector(Value val, std::vector<T>& out) {
  if (!val.IsArray()) return false;
  out.clear();
  ArrayView arr = val.AsArray();
  out.reserve(arr.size());
  for (Value item : arr) {
    T converted{};
    if (!ReadAs(item, converted)) return false;
    out.push_back(std::move(converted));
  }
  return true;
}

/// 把 JSON 对象读成 `std::map<std::string, T>`。
template <class T>
[[nodiscard]] bool ToMap(Value val, std::map<std::string, T>& out) {
  if (!val.IsObject()) return false;
  out.clear();
  for (auto entry : val.AsObject()) {
    T converted{};
    if (!ReadAs(entry.val, converted)) return false;
    out.emplace(std::string(entry.key), std::move(converted));
  }
  return true;
}

/// 把值读成 `std::optional<T>`：`null` 得到空 optional。
template <class T>
[[nodiscard]] bool ToOptional(Value val, std::optional<T>& out) {
  if (!val.IsValid()) return false;
  if (val.IsNull()) {
    out.reset();
    return true;
  }
  T converted{};
  if (!ReadAs(val, converted)) return false;
  out = std::move(converted);
  return true;
}

}  // namespace jsonpp

/// 支持 std::format("{}", value)。
template <>
struct std::formatter<jsonpp::Value> {
  constexpr auto parse(std::format_parse_context& ctx) { return ctx.begin(); }
  auto format(const jsonpp::Value& val, std::format_context& ctx) const {
    auto text = jsonpp::Write(val);
    return std::format_to(ctx.out(), "{}",
                          text.has_value() ? *text : std::string("null"));
  }
};

#endif  // JSONPP_HH_
