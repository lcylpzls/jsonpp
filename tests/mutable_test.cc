// 可变文档的测试：构建、序列化、键的生命周期、移动语义。

#include <string>
#include <utility>

#include <gtest/gtest.h>

#include "jsonpp.hh"

namespace {

// 把可变文档写出来再解析回来，便于断言结构。
jsonpp::Document WriteAndReparse(const jsonpp::MutDocument& doc) {
  auto text = jsonpp::Write(doc);
  EXPECT_TRUE(text.has_value());
  if (!text.has_value()) return jsonpp::Document{};
  auto parsed = jsonpp::Parse(*text);
  EXPECT_TRUE(parsed.has_value());
  return parsed.has_value() ? std::move(*parsed) : jsonpp::Document{};
}

}  // namespace

TEST(Mutable, BuildObject) {
  jsonpp::MutDocument doc;
  jsonpp::MutValue root = doc.Object();
  doc.SetRoot(root);
  ASSERT_TRUE(doc.Add(root, "id", doc.Int(7)));
  ASSERT_TRUE(doc.Add(root, "name", doc.String("widget")));
  ASSERT_TRUE(doc.Add(root, "ok", doc.Bool(true)));
  ASSERT_TRUE(doc.Add(root, "ratio", doc.Real(0.25)));
  ASSERT_TRUE(doc.Add(root, "none", doc.Null()));

  jsonpp::Document back = WriteAndReparse(doc);
  ASSERT_TRUE(back.valid());
  EXPECT_EQ(back.Root()["id"].AsInt(), 7);
  EXPECT_EQ(back.Root()["name"].AsString(), std::string_view("widget"));
  EXPECT_TRUE(back.Root()["ok"].AsBool());
  EXPECT_DOUBLE_EQ(back.Root()["ratio"].AsDouble(), 0.25);
  EXPECT_TRUE(back.Root()["none"].IsNull());
}

TEST(Mutable, BuildNested) {
  jsonpp::MutDocument doc;
  jsonpp::MutValue root = doc.Object();
  doc.SetRoot(root);

  jsonpp::MutValue tags = doc.Array();
  ASSERT_TRUE(doc.Append(tags, doc.String("x")));
  ASSERT_TRUE(doc.Append(tags, doc.String("y")));
  ASSERT_TRUE(doc.Add(root, "tags", tags));

  jsonpp::MutValue meta = doc.Object();
  ASSERT_TRUE(doc.Add(meta, "n", doc.Int(1)));
  ASSERT_TRUE(doc.Add(root, "meta", meta));

  jsonpp::Document back = WriteAndReparse(doc);
  EXPECT_EQ(back.Root()["tags"].Size(), std::size_t{2});
  EXPECT_EQ(back.Root()["tags"].At(1).AsString(), std::string_view("y"));
  EXPECT_EQ(back.Root()["meta"]["n"].AsInt(), 1);
}

TEST(Mutable, EmptyStringIsValidValue) {
  // 这是当初踩过的坑：空 string_view 的 data() 可能是 nullptr。
  jsonpp::MutDocument doc;
  jsonpp::MutValue root = doc.Object();
  doc.SetRoot(root);
  jsonpp::MutValue empty = doc.String(std::string_view{});
  ASSERT_TRUE(empty.IsValid());
  ASSERT_TRUE(doc.Add(root, "empty", empty));

  jsonpp::Document back = WriteAndReparse(doc);
  ASSERT_TRUE(back.valid());
  EXPECT_TRUE(back.Root()["empty"].IsString());
  EXPECT_EQ(back.Root()["empty"].AsString(), std::string_view(""));
}

TEST(Mutable, KeysOutliveDocument) {
  // 大量动态键：yyjson 不复制键，键由 MutDocument 保管。
  jsonpp::MutDocument doc;
  jsonpp::MutValue root = doc.Object();
  doc.SetRoot(root);

  std::string expected;
  for (int i = 0; i < 200; ++i) {
    std::string key = "k" + std::to_string(i);
    ASSERT_TRUE(doc.Add(root, key, doc.Int(i))) << key;
    expected += key;
  }
  // 局部 key 已销毁，序列化仍然必须正确。
  jsonpp::Document back = WriteAndReparse(doc);
  ASSERT_TRUE(back.valid());
  EXPECT_EQ(back.Root().Size(), std::size_t{200});
  EXPECT_EQ(back.Root()["k199"].AsInt(), 199);
}

TEST(Mutable, MoveTransfersOwnership) {
  jsonpp::MutDocument doc;
  jsonpp::MutValue root = doc.Object();
  doc.SetRoot(root);
  ASSERT_TRUE(doc.Add(root, "k", doc.Int(1)));

  jsonpp::MutDocument moved = std::move(doc);
  EXPECT_TRUE(moved.valid());
  EXPECT_FALSE(doc.valid());

  jsonpp::Document back = WriteAndReparse(moved);
  ASSERT_TRUE(back.valid());
  EXPECT_EQ(back.Root()["k"].AsInt(), 1);
}

TEST(Mutable, WriteWithoutRootFails) {
  // 文档有效但没有设置根：yyjson 拒绝序列化，返回明确的错误而不是输出 null。
  jsonpp::MutDocument empty;
  ASSERT_TRUE(empty.valid());
  auto text = jsonpp::Write(empty);
  EXPECT_FALSE(text.has_value());
  if (!text.has_value()) {
    EXPECT_FALSE(text.error().message.empty());
  }
}

TEST(Mutable, WriteExplicitNullRootSucceeds) {
  // 显式把根设成 null，才是输出 "null" 的正确方式。
  jsonpp::MutDocument doc;
  doc.SetRoot(doc.Null());
  auto text = jsonpp::Write(doc);
  ASSERT_TRUE(text.has_value());
  EXPECT_EQ(*text, std::string("null"));
}

TEST(Mutable, MutValueEquality) {
  jsonpp::MutDocument a;
  jsonpp::MutValue oa = a.Object();
  a.SetRoot(oa);
  a.Add(oa, "k", a.Int(1));

  jsonpp::MutDocument b;
  jsonpp::MutValue ob = b.Object();
  b.SetRoot(ob);
  b.Add(ob, "k", b.Int(1));

  EXPECT_TRUE(oa == ob);
}
