// 只读视图的测试：类型判定、取值、越界与缺键、遍历、相等比较。

#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "jsonpp.hh"

namespace {

const char kSample[] = R"({
  "name": "Harry",
  "age": 17,
  "score": 98.5,
  "vip": true,
  "tags": ["a", "b", "c"],
  "meta": {"x": 1, "y": 2},
  "nothing": null
})";

}  // namespace

TEST(Value, TypePredicates) {
  jsonpp::Document doc = std::move(*jsonpp::Parse(kSample));
  jsonpp::Value root = doc.Root();

  EXPECT_TRUE(root.IsObject());
  EXPECT_TRUE(root["name"].IsString());
  EXPECT_TRUE(root["age"].IsInt());
  EXPECT_TRUE(root["age"].IsNumber());
  EXPECT_TRUE(root["score"].IsReal());
  EXPECT_TRUE(root["vip"].IsBool());
  EXPECT_TRUE(root["tags"].IsArray());
  EXPECT_TRUE(root["meta"].IsObject());
  EXPECT_TRUE(root["nothing"].IsNull());

  EXPECT_FALSE(root["age"].IsString());
  EXPECT_FALSE(root["name"].IsNumber());
}

TEST(Value, TypedAccessors) {
  jsonpp::Document doc = std::move(*jsonpp::Parse(kSample));
  jsonpp::Value root = doc.Root();

  EXPECT_EQ(root["name"].AsString(), std::string_view("Harry"));
  EXPECT_EQ(root["age"].AsInt(), 17);
  EXPECT_EQ(root["age"].AsUint(), 17u);
  EXPECT_DOUBLE_EQ(root["score"].AsDouble(), 98.5);
  EXPECT_TRUE(root["vip"].AsBool());
}

TEST(Value, MissingKeyIsInvalid) {
  jsonpp::Document doc = std::move(*jsonpp::Parse(kSample));
  jsonpp::Value missing = doc.Root()["nope"];
  EXPECT_FALSE(missing.IsValid());
  EXPECT_FALSE(missing.IsString());
  EXPECT_TRUE(missing.AsString().empty());
  EXPECT_EQ(missing.AsInt(), 0);
}

TEST(Value, OutOfRangeIndexIsInvalid) {
  jsonpp::Document doc = std::move(*jsonpp::Parse(kSample));
  jsonpp::Value tags = doc.Root()["tags"];
  EXPECT_TRUE(tags.At(10).IsValid() == false);
}

TEST(Value, SizeAndNesting) {
  jsonpp::Document doc = std::move(*jsonpp::Parse(kSample));
  jsonpp::Value root = doc.Root();
  EXPECT_EQ(root.Size(), std::size_t{7});
  EXPECT_EQ(root["tags"].Size(), std::size_t{3});
  EXPECT_EQ(root["meta"]["y"].AsInt(), 2);
}

TEST(Value, EqualityComparesContent) {
  jsonpp::Document a = std::move(*jsonpp::Parse(R"({"k":[1,2]})"));
  jsonpp::Document b = std::move(*jsonpp::Parse(R"({"k":[1,2]})"));
  jsonpp::Document c = std::move(*jsonpp::Parse(R"({"k":[1,3]})"));
  EXPECT_TRUE(a.Root() == b.Root());
  EXPECT_TRUE(a.Root() != c.Root());
}

TEST(Value, ArrayIteration) {
  jsonpp::Document doc = std::move(*jsonpp::Parse(kSample));
  std::vector<std::string> collected;
  for (jsonpp::Value item : doc.Root()["tags"].AsArray()) {
    collected.emplace_back(item.AsString());
  }
  ASSERT_EQ(collected.size(), std::size_t{3});
  EXPECT_EQ(collected[0], std::string("a"));
  EXPECT_EQ(collected[2], std::string("c"));
}

TEST(Value, ObjectIteration) {
  jsonpp::Document doc = std::move(*jsonpp::Parse(kSample));
  std::size_t count = 0;
  bool saw_name = false;
  for (auto entry : doc.Root().AsObject()) {
    ++count;
    if (entry.key == "name") {
      saw_name = true;
      EXPECT_EQ(entry.val.AsString(), std::string_view("Harry"));
    }
  }
  EXPECT_EQ(count, std::size_t{7});
  EXPECT_TRUE(saw_name);
}

TEST(Value, ObjectViewContains) {
  jsonpp::Document doc = std::move(*jsonpp::Parse(kSample));
  jsonpp::ObjectView view = doc.Root().AsObject();
  EXPECT_TRUE(view.contains("name"));
  EXPECT_FALSE(view.contains("nope"));
  EXPECT_EQ(view["age"].AsInt(), 17);
}

TEST(Value, ViewOfWrongTypeIsInvalid) {
  jsonpp::Document doc = std::move(*jsonpp::Parse(R"({"k":1})"));
  EXPECT_FALSE(doc.Root()["k"].AsArray().valid());
  EXPECT_FALSE(doc.Root()["k"].AsObject().valid());
}
