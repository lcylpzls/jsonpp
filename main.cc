// json++ 的示例与自检程序。
//
// 只包含 jsonpp.hh，不涉及 yyjson 的任何类型或函数。
// 构建：
//   gcc -O2 -c src/yyjson.c -o yyjson.o
//   g++ -std=c++20 -O2 -I src main.cc yyjson.o -o jsonpp_demo
// 运行：成功时打印「全部通过」并返回 0。

#include <cstdio>
#include <format>
#include <map>
#include <string>
#include <vector>

#include "jsonpp.hh"

namespace {

int g_failures = 0;

void Check(bool condition, const char* text, int line) {
  if (!condition) {
    std::printf("失败：%s（第 %d 行）\n", text, line);
    ++g_failures;
  }
}

#define CHECK(cond) Check((cond), #cond, __LINE__)

// 解析、访问、序列化。
void DemoParseAndWrite() {
  auto doc = jsonpp::Parse(R"({"name":"Harry","age":17,"tags":["a","b"]})");
  CHECK(doc.has_value());
  if (!doc) return;

  jsonpp::Value root = doc->Root();
  CHECK(root.IsObject());
  CHECK(root["name"].AsString() == "Harry");
  CHECK(root["age"].AsInt() == 17);

  int tag_count = 0;
  for (jsonpp::Value tag : root["tags"].AsArray()) {
    CHECK(tag.IsString());
    ++tag_count;
  }
  CHECK(tag_count == 2);

  auto text = jsonpp::Write(*doc);
  CHECK(text.has_value());
  CHECK(*text == R"({"name":"Harry","age":17,"tags":["a","b"]})");
}

// 构造可变文档。
void DemoBuild() {
  jsonpp::MutDocument doc;
  jsonpp::MutValue obj = doc.Object();
  doc.SetRoot(obj);

  CHECK(doc.Add(obj, "id", doc.Int(7)));
  CHECK(doc.Add(obj, "name", doc.String("widget")));

  jsonpp::MutValue list = doc.Array();
  CHECK(doc.Append(list, doc.Int(1)));
  CHECK(doc.Append(list, doc.Int(2)));
  CHECK(doc.Add(obj, "items", list));

  auto text = jsonpp::Write(doc);
  CHECK(text.has_value());
  CHECK(*text == R"({"id":7,"name":"widget","items":[1,2]})");
}

// JSON Pointer 与补丁。
void DemoPointerAndPatch() {
  auto doc = jsonpp::Parse(R"({"a":{"b":42}})");
  CHECK(doc.has_value());
  CHECK(jsonpp::GetPointer(*doc, "/a/b").AsInt() == 42);

  auto patch_doc = jsonpp::Parse(R"([{"op":"add","path":"/c","value":1}])");
  CHECK(patch_doc.has_value());

  jsonpp::MutDocument out;
  auto patched = jsonpp::ApplyPatch(out, doc->Root(), patch_doc->Root());
  CHECK(patched.has_value());
  CHECK(patched->Get("c").AsInt() == 1);
}

// 与标准容器互操作。
void DemoContainers() {
  auto doc = jsonpp::Parse(R"({"nums":[1,2,3],"kv":{"x":1,"y":2}})");
  CHECK(doc.has_value());

  std::vector<int> nums;
  CHECK(jsonpp::ToVector(doc->Root()["nums"], nums));
  CHECK(nums.size() == 3 && nums[2] == 3);

  std::map<std::string, int> kv;
  CHECK(jsonpp::ToMap(doc->Root()["kv"], kv));
  CHECK(kv.at("y") == 2);

  std::string formatted = std::format("{}", doc->Root()["nums"]);
  CHECK(formatted == "[1,2,3]");
}

}  // namespace

int main() {
  DemoParseAndWrite();
  DemoBuild();
  DemoPointerAndPatch();
  DemoContainers();

  if (g_failures == 0) {
    std::printf("全部通过\n");
    return 0;
  }
  std::printf("共 %d 项失败\n", g_failures);
  return 1;
}