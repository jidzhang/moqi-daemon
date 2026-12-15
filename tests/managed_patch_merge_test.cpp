// managed_patch_merge_test —— 补丁文件归属守卫回归
// （2026-12-14 定案"rime_frost.custom.yaml 完全还给用户"的语义锁；
// 前身是 2026-11-08 档位升级事故的合并守卫锚——单文件合并架构随
// buildInProcCustomPatch 一并废止，用户 custom yaml 改由随包 schema 的
// 根级 __patch 链直接应用，产品只托管 moqi_runtime.yaml）。
// include 纪律：jsoncpp 先于裸 STL（MSVC <cmath> 崩，见 ChildProxy.h）。
#include <json/json.h>

#include "RimeCore.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using Moqi::buildLocalBehaviorPatch;
using Moqi::kRuntimePatchFileName;
using Moqi::kUserCustomFileName;
using Moqi::migrateLegacyManagedCustom;
using Moqi::startsWithManagedMark;
using Moqi::writeOwnedPatchFile;

static int g_pass = 0;
static int g_failed = 0;

static void check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (ok) {
    ++g_pass;
  } else {
    ++g_failed;
  }
}

static bool readFile(const std::filesystem::path& p, std::string* out) {
  std::ifstream in(p, std::ios::binary);
  if (!in) return false;
  out->assign(std::istreambuf_iterator<char>(in),
              std::istreambuf_iterator<char>());
  return true;
}

static void writeFile(const std::filesystem::path& p, const std::string& text) {
  std::filesystem::create_directories(p.parent_path());
  std::ofstream out(p, std::ios::binary | std::ios::trunc);
  out << text;
}

int main() {
  const auto tmp = std::filesystem::temp_directory_path() /
                   "moqi-patch-ownership-test";
  std::filesystem::remove_all(tmp);
  std::filesystem::create_directories(tmp);

  // 0) 托管标记判定：历代产品托管文件（Go 与 C++ 两代 marker 正文）都命中。
  check(startsWithManagedMark("# managed by moqi local engine\npatch:\n"),
        "C++ managed marker recognized");
  check(startsWithManagedMark("# managed by moqi local_behavior.json\n"),
        "Go legacy managed marker recognized");
  check(!startsWithManagedMark("# my own scheme set\npatch:\n"),
        "user file not marked");
  check(!startsWithManagedMark(""), "empty body not marked");

  // 1) 守卫写入：托管文件正常覆盖更新。
  const auto runtimePath = tmp / kRuntimePatchFileName;
  writeFile(runtimePath,
            "# managed by moqi local engine\npatch:\n  grammar/language: old\n");
  const bool wrote =
      writeOwnedPatchFile(runtimePath.wstring(),
                          "# managed by moqi local engine\npatch:\n"
                          "  grammar/language: zh-moqi\n");
  std::string body;
  check(wrote, "managed runtime file overwritten");
  readFile(runtimePath, &body);
  check(body.find("zh-moqi") != std::string::npos &&
            body.find("old") == std::string::npos,
        "new patch content on disk");

  // 2) 幂等：同内容再写不落盘。
  check(!writeOwnedPatchFile(runtimePath.wstring(), body),
        "identical content skipped");

  // 3) 无标记的同名文件（用户自建）不覆盖，内容逐字节保留。
  const std::string userText = "# my own runtime tweaks\npatch:\n  foo: 1\n";
  writeFile(runtimePath, userText);
  check(!writeOwnedPatchFile(runtimePath.wstring(),
                             "# managed by moqi local engine\npatch:\n"),
        "user-owned runtime file NOT overwritten");
  std::string after;
  readFile(runtimePath, &after);
  check(after == userText, "user file byte-identical");

  // 4) 迁移：旧版托管 custom.yaml（含 Go 时代 marker）删除。
  const auto customPath = tmp / kUserCustomFileName;
  writeFile(customPath,
            "# managed by moqi local_behavior.json\npatch:\n"
            "  grammar/language: zh-moqi-lite\n");
  check(migrateLegacyManagedCustom(tmp.wstring()),
        "legacy managed custom.yaml removed");
  check(!std::filesystem::exists(customPath), "legacy file gone");

  // 5) 迁移：无标记的用户 custom.yaml 原样保留。
  const std::string userCustom = "# my own scheme set\npatch:\n  bar: 2\n";
  writeFile(customPath, userCustom);
  check(!migrateLegacyManagedCustom(tmp.wstring()),
        "user custom.yaml not touched by migration");
  std::string kept;
  readFile(customPath, &kept);
  check(kept == userCustom, "user custom.yaml byte-identical");

  // 6) 迁移幂等：文件已不在时安静返回 false（不报错）。
  std::filesystem::remove(customPath);
  check(!migrateLegacyManagedCustom(tmp.wstring()),
        "migration on missing file is a no-op");

  // 7) 生成器出口仍以托管标记开头（runtime 文件永远自证托管）。
  const std::string patch = buildLocalBehaviorPatch(L"");
  check(startsWithManagedMark(patch),
        "generated patch body carries managed marker");

  std::filesystem::remove_all(tmp);
  std::printf("\n%d passed, %d failed\n", g_pass, g_failed);
  return g_failed == 0 ? 0 : 1;
}
