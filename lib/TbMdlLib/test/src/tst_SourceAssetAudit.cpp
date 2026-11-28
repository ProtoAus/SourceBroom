/* Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later */

#include "TestParserStatus.h"
#include "base/Logger.h"
#include "fs/PathMatcher.h"
#include "fs/TraversalMode.h"
#include "gl/Material.h"
#include "mdl/CatchConfig.h"
#include "mdl/Entity.h"
#include "mdl/EntityDefinition.h"
#include "mdl/EntityModel.h" // IWYU pragma: keep
#include "mdl/EntityPropertiesVariableStore.h"
#include "mdl/GameConfig.h"
#include "mdl/GameFileSystem.h"
#include "mdl/LoadEntityDefinitions.h"
#include "mdl/LoadEntityModel.h"
#include "mdl/LoadTexture.h"
#include "mdl/ModelDefinition.h"
#include "mdl/ModelSpecification.h"
#include "mdl/SourceContent.h"

#include "kd/result.h"
#include "kd/string_utils.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <regex>
#include <set>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace tb::mdl
{
namespace
{

class AuditLogger : public Logger
{
public:
  std::vector<std::pair<LogLevel, std::string>> messages;

private:
  void doLog(const LogLevel level, const std::string_view message) override
  {
    messages.emplace_back(level, std::string{message});
  }
};

// Group similar failures: quoted names, paths and numbers vary per asset.
std::string category(const std::string& message)
{
  static const auto quoted = std::regex{R"('[^']*')"};
  static const auto path =
    std::regex{R"([A-Za-z0-9_./-]+(\.(vmt|vtf|mdl|vvd|vtx)|/[A-Za-z0-9_-]+(?= not found)))"};
  static const auto number = std::regex{R"(\b[0-9]+\b)"};
  auto result = std::regex_replace(message, quoted, "'…'");
  result = std::regex_replace(result, path, "<file>");
  return std::regex_replace(result, number, "N");
}

using Failures = std::map<std::string, std::vector<std::string>>;

// Empty variables count as unset, so a wrapper can clear an input.
const char* env(const char* name)
{
  const auto* value = std::getenv(name);
  return value && *value ? value : nullptr;
}

// Verbose audits keep each asset's raw message next to it.
void record(Failures& failures, const std::string& message, const std::string& asset)
{
  const auto verbose = env("SOURCEBROOM_AUDIT_VERBOSE") != nullptr;
  failures[category(message)].push_back(verbose ? asset + "  [" + message + "]" : asset);
}

void report(const std::string& title, const size_t total, const Failures& failures)
{
  const auto verbose = env("SOURCEBROOM_AUDIT_VERBOSE") != nullptr;
  auto failed = std::set<std::string>{};
  auto sorted = std::vector<std::pair<std::string, const std::vector<std::string>*>>{};
  for (const auto& [key, assets] : failures)
  {
    sorted.emplace_back(key, &assets);
    failed.insert(assets.begin(), assets.end());
  }
  std::ranges::sort(sorted, [](const auto& lhs, const auto& rhs) {
    return lhs.second->size() > rhs.second->size();
  });
  std::cout << "AUDIT " << title << " total=" << total << " with_issues=" << failed.size()
            << '\n';
  for (const auto& [key, assets] : sorted)
  {
    std::cout << "  " << assets->size() << "x " << key << '\n';
    const auto shown = verbose ? assets->size() : std::min(assets->size(), size_t{4});
    for (size_t i = 0; i < shown; ++i)
    {
      std::cout << "      " << (*assets)[i] << '\n';
    }
  }
}

} // namespace

// Read-only audit of an installed Source game through the production entity-model and
// material loaders. Inputs (all optional except the game directory):
//   SOURCEBROOM_AUDIT_GAME       directory containing gameinfo.txt
//   SOURCEBROOM_AUDIT_FGD        FGD whose point-entity models/sprites are loaded
//   SOURCEBROOM_AUDIT_MODELS     virtual directory whose .mdl files are loaded
//   SOURCEBROOM_AUDIT_MATERIALS  virtual directory whose .vmt files are decoded
//   SOURCEBROOM_AUDIT_DISABLED_MOUNTS  Steam app IDs of gameinfo mounts to leave out
//   SOURCEBROOM_AUDIT_COUNT      "<virtual directory> <extension>" to count files of
//   SOURCEBROOM_AUDIT_VERBOSE    list every affected asset, not just examples
TEST_CASE("Source installed asset audit opt-in", "[.source-asset-audit]")
{
  const auto* game = env("SOURCEBROOM_AUDIT_GAME");
  REQUIRE(game);
  auto logger = AuditLogger{};
  auto fs = GameFileSystem{};
  // The games this one mounts by Steam app ID, and optionally some of them left out.
  {
    auto stream = std::ifstream{std::filesystem::path{game} / "gameinfo.txt"};
    const auto text = std::string{std::istreambuf_iterator<char>{stream}, {}};
    for (const auto& mount : sourceMounts(text) | kdl::value())
    {
      std::cout << "AUDIT mount app=" << mount.appId << " name=\"" << mount.name
                << "\" installed=" << mount.installed << "\n";
    }
  }
  if (const auto* disabled = env("SOURCEBROOM_AUDIT_DISABLED_MOUNTS"))
  {
    fs.setDisabledSourceMounts(kdl::str_split(disabled, " "));
  }
  REQUIRE(fs.initializeSource(game, logger).is_success());
  if (const auto* count = env("SOURCEBROOM_AUDIT_COUNT"))
  {
    // Number of files of one extension under a virtual directory, e.g. "materials .vmt".
    const auto parts = kdl::str_split(count, " ");
    REQUIRE(parts.size() == 2);
    const auto found = fs.find(
      parts[0], fs::TraversalMode::Recursive, fs::makeExtensionPathMatcher({parts[1]}));
    REQUIRE(found.is_success());
    std::cout << "AUDIT count " << count << " = " << found.value().size() << "\n";
  }
  fs.finishInitialLoad();

  const auto materialConfig = MaterialConfig{};
  const auto loadMaterial = [](const std::filesystem::path& path) {
    return gl::Material{path.generic_string(), nullptr};
  };

  auto modelOwners = std::map<std::filesystem::path, std::string>{};
  if (const auto* fgd = env("SOURCEBROOM_AUDIT_FGD"))
  {
    auto status = TestParserStatus{};
    const auto definitions =
      loadEntityDefinitions(fgd, RgbaF{1, 1, 1, 1}, status, true) | kdl::value();
    for (const auto& definition : definitions)
    {
      if (!definition.pointEntityDefinition)
      {
        continue;
      }
      // Evaluate like an entity with no properties, so fixed studio paths with
      // entity-driven skin/body still resolve.
      const auto& modelDefinition = definition.pointEntityDefinition->modelDefinition;
      const auto entity = Entity{};
      auto spec =
        modelDefinition.modelSpecification(EntityPropertiesVariableStore{entity});
      if (spec.is_error())
      {
        spec = modelDefinition.defaultModelSpecification();
      }
      if (spec.is_success() && !(spec | kdl::value()).path.empty())
      {
        modelOwners.emplace((spec | kdl::value()).path, definition.name);
      }
    }
  }
  if (const auto* directory = env("SOURCEBROOM_AUDIT_MODELS"))
  {
    for (const auto& path :
         fs.find(directory, fs::TraversalMode::Recursive, fs::makeExtensionPathMatcher({".mdl"}))
           | kdl::value())
    {
      modelOwners.emplace(path, "");
    }
  }
  if (!modelOwners.empty())
  {
    auto failures = Failures{};
    for (const auto& [path, owner] : modelOwners)
    {
      const auto label =
        owner.empty() ? path.generic_string() : owner + " -> " + path.generic_string();
      logger.messages.clear();
      auto result = loadEntityModelSync(fs, materialConfig, path, loadMaterial, logger);
      if (result.is_error())
      {
        record(failures, std::get<Error>(result.error()).msg, label);
      }
      for (const auto& [level, message] : logger.messages)
      {
        if (level == LogLevel::Warn || level == LogLevel::Error)
        {
          record(failures, "(log) " + message, label);
        }
      }
    }
    report("entity-models", modelOwners.size(), failures);
  }

  if (const auto* directory = env("SOURCEBROOM_AUDIT_MATERIALS"))
  {
    const auto materials =
      fs.find(directory, fs::TraversalMode::Recursive, fs::makeExtensionPathMatcher({".vmt"}))
      | kdl::value();
    auto failures = Failures{};
    for (const auto& path : materials)
    {
      logger.messages.clear();
      auto result = loadTexture(path, path.generic_string(), fs);
      if (result.is_error())
      {
        record(failures, std::get<Error>(result.error()).msg, path.generic_string());
      }
      for (const auto& [level, message] : logger.messages)
      {
        if (level == LogLevel::Warn || level == LogLevel::Error)
        {
          record(failures, "(log) " + message, path.generic_string());
        }
      }
    }
    report("materials", materials.size(), failures);
  }
}

} // namespace tb::mdl
