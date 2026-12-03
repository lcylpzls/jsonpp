// 容器互操作、格式化与序列化选项的测试。

#include <cstdint>
#include <format>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "jsonpp.hh"

namespace {

jsonpp::Document Doc(std::string_view text) {
  auto parsed = jsonpp::Parse(text);
  EXPECT_TRUE(parsed.has_value());
  return parsed.has_value() ? std::move(*parsed) : jsonpp::Document{};
}

}  // namespace

TEST(ReadAs, Scalars) {
  jsonpp::Document doc = Doc(R"({"i":-5,"u":7,"d":1.5,"b":true,"s":"x"})");
  jsonpp::Value root = doc.Root();

  int i = 0;
  EXPECT_TRUE(jsonpp::ReadAs(root["i"], i));
  EXPECT_EQ(i, -5);

  std::uint32_t u = 0;
  EXPECT_TRUE(jsonpp::ReadAs(root["u"], u));
  EXPECT_EQ(u, 7u);

  double d = 0;
  EXPECT_TRUE(jsonpp::ReadAs(root["d"], d));
  EXPECT_DOUBLE_EQ(d, 1.5);

  bool b = false;
  EXPECT_TRUE(jsonpp::ReadAs(root["b"], b));
  EXPECT_TRUE(b);

  std::string s;
  EXPECT_TRUE(jsonpp::ReadAs(root["s"], s));
  EXPECT_EQ(s, std::string("x"));
}

TEST(ReadAs, WrongTypeLeavesOutUntouched) {
  jsonpp::Document doc = Doc(R"({"s":"x"})");
  int value = 123;
  EXPECT_FALSE(jsonpp::ReadAs(doc.Root()["s"], value));
  EXPECT_EQ(value, 123);
}

TEST(ReadAs, OutOfRangeIntegersRejected) {
  jsonpp::Document doc = Doc(R"({"big":300})");
  std::uint8_t small = 0;
  EXPECT_FALSE(jsonpp::ReadAs(doc.Root()["big"], small));

  jsonpp::Document negative = Doc(R"({"neg":-1})");
  unsigned int u = 0;
  EXPECT_FALSE(jsonpp::ReadAs(negative.Root()["neg"], u));
}

TEST(ToVector, ReadsArray) {
  jsonpp::Document doc = Doc(R"([1,2,3])");
  std::vector<int> out;
  ASSERT_TRUE(jsonpp::ToVector(doc.Root(), out));
  ASSERT_EQ(out.size(), std::size_t{3});
  EXPECT_EQ(out[2], 3);
}

TEST(ToVector, RejectsNonArray) {
  jsonpp::Document doc = Doc(R"({"k":1})");
  std::vector<int> out;
  EXPECT_FALSE(jsonpp::ToVector(doc.Root(), out));
}

TEST(ToVector, RejectsMixedTypes) {
  jsonpp::Document doc = Doc(R"([1,"two"])");
  std::vector<int> out;
  EXPECT_FALSE(jsonpp::ToVector(doc.Root(), out));
}

TEST(ToMap, ReadsObject) {
  jsonpp::Document doc = Doc(R"({"a":1,"b":2})");
  std::map<std::string, int> out;
  ASSERT_TRUE(jsonpp::ToMap(doc.Root(), out));
  EXPECT_EQ(out.size(), std::size_t{2});
  EXPECT_EQ(out["b"], 2);
}

TEST(ToOptional, NullBecomesEmpty) {
  jsonpp::Document doc = Doc(R"({"none":null,"some":5})");

  std::optional<int> none = 42;
  EXPECT_TRUE(jsonpp::ToOptional(doc.Root()["none"], none));
  EXPECT_FALSE(none.has_value());

  std::optional<int> some;
  EXPECT_TRUE(jsonpp::ToOptional(doc.Root()["some"], some));
  ASSERT_TRUE(some.has_value());
  EXPECT_EQ(*some, 5);
}

TEST(Format, ValueFormats) {
  jsonpp::Document doc = Doc(R"({"k":1})");
  EXPECT_EQ(std::format("{}", doc.Root()), std::string(R"({"k":1})"));
}

TEST(Write, ProducesParseableText) {
  jsonpp::Document doc = Doc(R"({"a":[1,2],"b":"x","c":null})");
  auto text = jsonpp::Write(doc);
  ASSERT_TRUE(text.has_value());

  auto again = jsonpp::Parse(*text);
  ASSERT_TRUE(again.has_value());
  EXPECT_TRUE((*again).Root() == doc.Root());
}

TEST(Write, ValueSubset) {
  jsonpp::Document doc = Doc(R"({"a":1,"b":2})");
  auto text = jsonpp::Write(doc.Root()["a"]);
  ASSERT_TRUE(text.has_value());
  EXPECT_EQ(*text, std::string("1"));
}

TEST(Write, InvalidValueFails) {
  jsonpp::Value nothing;
  auto text = jsonpp::Write(nothing);
  EXPECT_FALSE(text.has_value());
}

TEST(Write, PrettyFlagIndents) {
  jsonpp::Document doc = Doc(R"({"a":1})");
  auto compact = jsonpp::Write(doc);
  auto pretty = jsonpp::Write(doc, YYJSON_WRITE_PRETTY);
  ASSERT_TRUE(compact.has_value());
  ASSERT_TRUE(pretty.has_value());
  EXPECT_TRUE(pretty->find('\n') != std::string::npos);
  EXPECT_TRUE(compact->find('\n') == std::string::npos);
}

TEST(RoundTrip, UnicodeSurvives) {
  jsonpp::Document doc = Doc(R"({"cn":"中文","emoji":"😀"})");
  auto text = jsonpp::Write(doc);
  ASSERT_TRUE(text.has_value());
  auto again = jsonpp::Parse(*text);
  ASSERT_TRUE(again.has_value());
  EXPECT_EQ((*again).Root()["cn"].AsString(), std::string_view("中文"));
  EXPECT_EQ((*again).Root()["emoji"].AsString(), std::string_view("😀"));
}
