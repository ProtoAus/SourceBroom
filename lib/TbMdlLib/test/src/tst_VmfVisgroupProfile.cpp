/* Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later */
#include "mdl/Map_NativeVisgroups.h"
#include "mdl/NativeVisgroups.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace tb::mdl
{
namespace
{

std::string readFile(const char* path)
{
  auto stream = std::ifstream{path, std::ios::binary};
  auto buffer = std::ostringstream{};
  buffer << stream.rdbuf();
  return buffer.str();
}

// Stable text form of the scene-supplied member context, for before/after diffs.
std::string describe(const NativeVisgroupView& view)
{
  auto nativeIds = std::map<NativeVisgroupMemberId, std::string>{};
  for (const auto& member : view.metadata.members)
  {
    nativeIds.emplace(member.id, member.nativeId);
  }
  auto out = std::ostringstream{};
  out << "refusal=" << view.metadata.refusalReason << "\n";
  for (size_t i = 0; i < view.metadata.members.size(); ++i)
  {
    const auto& member = view.metadata.members[i];
    const auto& display = view.members[i];
    out << member.nativeId << " kind=" << int(member.kind) << " active=" << member.active
        << " projected=" << member.projected << " editable=" << member.editable
        << " owner=" << (member.owner ? nativeIds[*member.owner] : "-")
        << " vis=" << (display.effectiveNativeVisibility ? "set" : "-")
        << " context=" << member.contextRefusalReason
        << " refusal=" << member.refusalReason << "\n";
  }
  return out.str();
}

} // namespace

// Opt-in: SOURCEBROOM_PROFILE_VMF=<map.vmf> [SOURCEBROOM_PROFILE_DUMP=<out.txt>]
// [SOURCEBROOM_PROFILE_ITERATIONS=<repeat count after the first call, default 15>].
// Times the visgroup view the Map inspector rebuilds after each edit.
TEST_CASE("Native visgroup view profiling opt-in", "[.][profiling][visgroups]")
{
  const auto* path = std::getenv("SOURCEBROOM_PROFILE_VMF");
  if (!path)
  {
    SKIP("SOURCEBROOM_PROFILE_VMF is not set");
  }
  using Clock = std::chrono::steady_clock;
  const auto ms = [](const auto duration) {
    return std::chrono::duration<double, std::milli>(duration).count();
  };

  const auto loadStart = Clock::now();
  auto scene = VmfScene::read(readFile(path), vm::bbox3d{VmfScene::PreviewWorldExtent});
  const auto loadEnd = Clock::now();

  const auto firstStart = Clock::now();
  auto first = scene.visgroupView(scene.world());
  const auto firstMs = ms(Clock::now() - firstStart);
  auto times = std::vector<double>{};
  const auto* iterationText = std::getenv("SOURCEBROOM_PROFILE_ITERATIONS");
  const auto iterations = iterationText ? std::atoi(iterationText) : 15;
  for (int i = 0; i < iterations; ++i)
  {
    const auto start = Clock::now();
    const auto view = scene.visgroupView(scene.world());
    times.push_back(ms(Clock::now() - start));
    CHECK(describe(view) == describe(first));
  }
  std::ranges::sort(times);

  auto editable = size_t{0};
  for (const auto& member : first.metadata.members)
  {
    editable += member.editable ? 1 : 0;
  }
  if (const auto* dump = std::getenv("SOURCEBROOM_PROFILE_DUMP"))
  {
    std::ofstream{dump} << describe(first);
  }
  std::cout << "VISGROUP_VIEW load_ms=" << ms(loadEnd - loadStart)
            << " first_ms=" << firstMs << " members=" << first.metadata.members.size()
            << " editable=" << editable
            << " min_ms=" << (times.empty() ? 0.0 : times.front())
            << " median_ms=" << (times.empty() ? 0.0 : times[times.size() / 2])
            << " max_ms=" << (times.empty() ? 0.0 : times.back()) << std::endl;
}

} // namespace tb::mdl
