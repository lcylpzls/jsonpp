// JSON Pointer 与补丁的测试。

#include <string>

#include <gtest/gtest.h>

#include "jsonpp.hh"

namespace {

jsonpp::Document Doc(std::string_view text) {
  auto parsed = jsonpp::Parse(text);
  EXPECT_TRUE(parsed.has_value());
  return parsed.has_value() ? std::move(*parsed) : jsonpp::Document{};
}

std::string Text(const jsonpp::MutDocument& doc) {
  auto written = jsonpp::Write(doc);
  EXPECT_TRUE(written.has_value());
  return written.has_value() ? *written : std::string();
}

}  // namespace

TEST(Pointer, GetExisting) {
  jsonpp::Document doc = Doc(R"({"a":{"b":[10,20]}})");
  EXPECT_EQ(jsonpp::GetPointer(doc, "/a/b/1").AsInt(), 20);
  EXPECT_EQ(jsonpp::GetPointer(doc.Root(), "/a/b/0").AsInt(), 10);
}

TEST(Pointer, GetMissingReturnsInvalid) {
  jsonpp::Document doc = Doc(R"({"a":1})");
  EXPECT_FALSE(jsonpp::GetPointer(doc, "/nope").IsValid());
  EXPECT_FALSE(jsonpp::GetPointer(doc, "/a/b").IsValid());
}

TEST(Pointer, RootPointer) {
  jsonpp::Document doc = Doc(R"({"a":1})");
  EXPECT_TRUE(jsonpp::GetPointer(doc, "").IsObject());
}

TEST(Pointer, SetCreatesIntermediate) {
  jsonpp::MutDocument doc;
  jsonpp::MutValue root = doc.Object();
  doc.SetRoot(root);

  ASSERT_TRUE(jsonpp::SetPointer(doc, "/user/name", doc.String("bob")));
  const std::string text = Text(doc);
  auto back = jsonpp::Parse(text);
  ASSERT_TRUE(back.has_value());
  EXPECT_EQ((*back).Root()["user"]["name"].AsString(),
            std::string_view("bob"));
}

TEST(Patch, AddMember) {
  jsonpp::Document orig = Doc(R"({"a":1})");
  jsonpp::Document patch = Doc(R"([{"op":"add","path":"/b","value":2}])");

  jsonpp::MutDocument out;
  auto result = jsonpp::ApplyPatch(out, orig.Root(), patch.Root());
  ASSERT_TRUE(result.has_value());
  out.SetRoot(*result);

  auto back = jsonpp::Parse(Text(out));
  ASSERT_TRUE(back.has_value());
  EXPECT_EQ((*back).Root()["a"].AsInt(), 1);
  EXPECT_EQ((*back).Root()["b"].AsInt(), 2);
}

TEST(Patch, ReplaceAndRemove) {
  jsonpp::Document orig = Doc(R"({"a":1,"b":2})");
  jsonpp::Document patch = Doc(
      R"([{"op":"replace","path":"/a","value":9},)"
      R"({"op":"remove","path":"/b"}])");

  jsonpp::MutDocument out;
  auto result = jsonpp::ApplyPatch(out, orig.Root(), patch.Root());
  ASSERT_TRUE(result.has_value());
  out.SetRoot(*result);

  auto back = jsonpp::Parse(Text(out));
  ASSERT_TRUE(back.has_value());
  EXPECT_EQ((*back).Root()["a"].AsInt(), 9);
  EXPECT_FALSE((*back).Root()["b"].IsValid());
}

TEST(Patch, FailingTestOpReportsError) {
  jsonpp::Document orig = Doc(R"({"a":1})");
  jsonpp::Document patch =
      Doc(R"([{"op":"test","path":"/a","value":2}])");

  jsonpp::MutDocument out;
  auto result = jsonpp::ApplyPatch(out, orig.Root(), patch.Root());
  EXPECT_FALSE(result.has_value());
  if (!result.has_value()) {
    EXPECT_FALSE(result.error().message.empty());
  }
}

TEST(Patch, InvalidPatchShapeFails) {
  jsonpp::Document orig = Doc(R"({"a":1})");
  jsonpp::Document patch = Doc(R"({"op":"add"})");  // 不是数组

  jsonpp::MutDocument out;
  auto result = jsonpp::ApplyPatch(out, orig.Root(), patch.Root());
  EXPECT_FALSE(result.has_value());
}

TEST(MergePatch, NullDeletesAndScalarReplaces) {
  jsonpp::Document orig = Doc(R"({"a":1,"b":2})");
  jsonpp::Document patch = Doc(R"({"b":null,"c":3})");

  jsonpp::MutDocument out;
  jsonpp::MutValue merged = jsonpp::ApplyMergePatch(out, orig.Root(), patch.Root());
  ASSERT_TRUE(merged.IsValid());
  out.SetRoot(merged);

  auto back = jsonpp::Parse(Text(out));
  ASSERT_TRUE(back.has_value());
  EXPECT_EQ((*back).Root()["a"].AsInt(), 1);
  EXPECT_FALSE((*back).Root()["b"].IsValid());
  EXPECT_EQ((*back).Root()["c"].AsInt(), 3);
}

TEST(MergePatch, NestedObjectsMerge) {
  jsonpp::Document orig = Doc(R"({"o":{"x":1,"y":2}})");
  jsonpp::Document patch = Doc(R"({"o":{"y":20,"z":30}})");

  jsonpp::MutDocument out;
  jsonpp::MutValue merged = jsonpp::ApplyMergePatch(out, orig.Root(), patch.Root());
  out.SetRoot(merged);

  auto back = jsonpp::Parse(Text(out));
  ASSERT_TRUE(back.has_value());
  EXPECT_EQ((*back).Root()["o"]["x"].AsInt(), 1);
  EXPECT_EQ((*back).Root()["o"]["y"].AsInt(), 20);
  EXPECT_EQ((*back).Root()["o"]["z"].AsInt(), 30);
}
