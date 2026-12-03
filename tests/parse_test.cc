// 解析相关的测试：合法输入、非法输入、错误位置、就地解析。

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "jsonpp.hh"

namespace {

jsonpp::Document ParseOk(std::string_view text) {
  auto doc = jsonpp::Parse(text);
  EXPECT_TRUE(doc.has_value());
  return doc.has_value() ? std::move(*doc) : jsonpp::Document{};
}

}  // namespace

TEST(Parse, ScalarRoots) {
  EXPECT_TRUE(ParseOk("null").Root().IsNull());
  EXPECT_TRUE(ParseOk("true").Root().AsBool());
  EXPECT_EQ(ParseOk("42").Root().AsInt(), 42);
  EXPECT_EQ(ParseOk("-7").Root().AsInt(), -7);
  EXPECT_DOUBLE_EQ(ParseOk("3.5").Root().AsDouble(), 3.5);
  EXPECT_EQ(ParseOk(R"("hi")").Root().AsString(), std::string_view("hi"));
}

TEST(Parse, ContainersAndNesting) {
  jsonpp::Document doc =
      ParseOk(R"({"a":[1,2,{"b":true}],"c":{"d":null}})");
  jsonpp::Value root = doc.Root();
  ASSERT_TRUE(root.IsObject());
  EXPECT_TRUE(root["a"].IsArray());
  EXPECT_EQ(root["a"].Size(), std::size_t{3});
  EXPECT_EQ(root["a"].At(1).AsInt(), 2);
  EXPECT_TRUE(root["a"].At(2)["b"].AsBool());
  EXPECT_TRUE(root["c"]["d"].IsNull());
}

TEST(Parse, UnicodeEscapes) {
  jsonpp::Document doc = ParseOk(R"("\u4e2d\u6587\u00e9")");
  // \u4e2d\u6587 是「中文」，\u00e9 是 é（UTF-8 两字节）。
  EXPECT_EQ(doc.Root().AsString(), std::string_view("中文é"));
}

TEST(Parse, WhitespaceAround) {
  jsonpp::Document doc = ParseOk("  \n\t{\r\n  \"k\" : 1 }  ");
  EXPECT_EQ(doc.Root()["k"].AsInt(), 1);
}

TEST(Parse, EmptyContainers) {
  EXPECT_EQ(ParseOk("[]").Root().Size(), std::size_t{0});
  EXPECT_EQ(ParseOk("{}").Root().Size(), std::size_t{0});
}

TEST(Parse, CountsAndSizes) {
  jsonpp::Document doc = ParseOk(R"({"a":1,"b":2,"c":[3,4]})");
  EXPECT_TRUE(doc.ReadSize() > 0);
  EXPECT_TRUE(doc.ValueCount() > 0);
}

TEST(Parse, InvalidInputsFail) {
  const std::string_view bad[] = {
      "",           // 空输入
      "{",          // 未闭合
      "[1,2",       // 未闭合数组
      "{\"a\":}",   // 缺值
      "nul",        // 不完整字面量
      "1 2",        // 尾部多余内容
      "\"unterminated",
      "{'a':1}",    // 单引号不合法
  };
  for (std::string_view text : bad) {
    auto doc = jsonpp::Parse(text);
    EXPECT_FALSE(doc.has_value()) << "输入：" << text;
    if (!doc.has_value()) {
      EXPECT_FALSE(doc.error().message.empty());
      EXPECT_TRUE(doc.error().position <= text.size());
    }
  }
}

TEST(Parse, ErrorPositionPointsAtProblem) {
  auto doc = jsonpp::Parse(R"({"a":1,})");
  ASSERT_FALSE(doc.has_value());
  // 末尾多余的逗号，位置应在末尾附近。
  EXPECT_TRUE(doc.error().position >= 5);
}

TEST(Parse, LargeNumbers) {
  jsonpp::Document big = ParseOk("9223372036854775807");
  EXPECT_EQ(big.Root().AsInt(), 9223372036854775807LL);
  jsonpp::Document huge = ParseOk("18446744073709551615");
  EXPECT_EQ(huge.Root().AsUint(), 18446744073709551615ULL);
}

TEST(Parse, InSituStringOverloadPadsAutomatically) {
  std::string buffer = R"({"name":"bob"})";
  const std::size_t original = buffer.size();
  auto doc = jsonpp::ParseInSitu(buffer);
  ASSERT_TRUE(doc.has_value());
  EXPECT_EQ(doc->Root()["name"].AsString(), std::string_view("bob"));
  EXPECT_EQ(buffer.size(), original);  // 长度已恢复
}

TEST(Parse, InSituSpanRequiresPadding) {
  // 显式验证契约：缓冲区尾部留出 YYJSON_PADDING_SIZE 字节，才不会越界。
  std::string json = R"({"a":[1,2]})";
  std::vector<char> buffer(json.begin(), json.end());
  buffer.resize(buffer.size() + YYJSON_PADDING_SIZE, '\0');
  auto doc = jsonpp::ParseInSitu(
      std::span<char>(buffer.data(), json.size()));
  ASSERT_TRUE(doc.has_value());
  EXPECT_EQ(doc->Root()["a"].At(1).AsInt(), 2);
}

TEST(Parse, DocumentIsMovable) {
  jsonpp::Document a = ParseOk("1");
  jsonpp::Document b = std::move(a);
  EXPECT_TRUE(b.valid());
  EXPECT_FALSE(a.valid());
}
