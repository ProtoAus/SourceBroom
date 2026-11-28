/*
 Copyright (C) 2026 Kristian Duske

 This file is part of TrenchBroom.

 TrenchBroom is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 TrenchBroom is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with TrenchBroom. If not, see <http://www.gnu.org/licenses/>.
 */

#include "base/Logger.h"
#include "base/LoggingHub.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <semaphore>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace tb
{
namespace
{

using LoggedMessage = std::tuple<LogLevel, std::string>;

class TestLogger : public Logger
{
public:
  std::vector<LoggedMessage> messages;

private:
  void doLog(const LogLevel level, const std::string_view message) override
  {
    messages.emplace_back(level, std::string{message});
  }
};

} // namespace

TEST_CASE("LoggingHub")
{
  auto hub = LoggingHub{};
  auto logger = TestLogger{};

  SECTION("caches messages until a target logger is set")
  {
    hub.log(LogLevel::Info, "asdf");
    hub.log(LogLevel::Error, "fdsa");

    REQUIRE(logger.messages.empty());

    hub.setTargetLogger(&logger);

    CHECK(
      logger.messages
      == std::vector<LoggedMessage>{{LogLevel::Info, "asdf"}, {LogLevel::Error, "fdsa"}});
  }

  SECTION("passes messages on directly once a target logger is set")
  {
    hub.setTargetLogger(&logger);
    REQUIRE(logger.messages.empty());

    hub.log(LogLevel::Info, "asdf");

    CHECK(logger.messages == std::vector<LoggedMessage>{{LogLevel::Info, "asdf"}});
  }

  SECTION("caches messages again after the target logger is unset")
  {
    hub.setTargetLogger(&logger);
    hub.log(LogLevel::Info, "asdf");
    REQUIRE(logger.messages.size() == 1u);

    hub.setTargetLogger(nullptr);
    hub.log(LogLevel::Error, "fdsa");

    // the message was cached instead of being passed on
    CHECK(logger.messages == std::vector<LoggedMessage>{{LogLevel::Info, "asdf"}});

    hub.setTargetLogger(&logger);

    CHECK(
      logger.messages
      == std::vector<LoggedMessage>{{LogLevel::Info, "asdf"}, {LogLevel::Error, "fdsa"}});
  }

  SECTION("setting a target logger twice does not repeat the cached messages")
  {
    hub.log(LogLevel::Info, "asdf");

    hub.setTargetLogger(&logger);
    REQUIRE(logger.messages.size() == 1u);

    hub.setTargetLogger(&logger);

    CHECK(logger.messages == std::vector<LoggedMessage>{{LogLevel::Info, "asdf"}});
  }
}

TEST_CASE("LoggingHub detaches a target only after its active worker callback returns")
{
  struct State
  {
    std::binary_semaphore entered{0};
    std::binary_semaphore release{0};
    std::atomic_bool active{false};
    std::atomic_bool timedOut{false};
    std::atomic_int calls{0};
  };
  class BlockingLogger : public Logger
  {
    State& m_state;

  public:
    explicit BlockingLogger(State& state)
      : m_state{state}
    {
    }

  private:
    void doLog(LogLevel, std::string_view) override
    {
      ++m_state.calls;
      m_state.active.store(true);
      m_state.entered.release();
      if (!m_state.release.try_acquire_for(std::chrono::seconds{5}))
      {
        m_state.timedOut.store(true);
      }
      m_state.active.store(false);
    }
  };
  auto hub = LoggingHub{};
  auto state = State{};
  auto target = std::make_unique<BlockingLogger>(state);
  hub.setTargetLogger(target.get());
  auto writer = std::jthread{[&](const std::stop_token stop) {
    auto unblock = std::stop_callback{stop, [&] { state.release.release(); }};
    hub.log(LogLevel::Error, "worker deferred-index failure");
  }};
  REQUIRE(state.entered.try_acquire_for(std::chrono::seconds{5}));
  auto detacherEntered = std::binary_semaphore{0};
  auto activeAfterDetach = std::atomic_bool{true};
  auto detacher = std::jthread{[&] {
    detacherEntered.release();
    hub.setTargetLogger(nullptr);
    activeAfterDetach.store(state.active.load());
  }};
  REQUIRE(detacherEntered.try_acquire_for(std::chrono::seconds{5}));
  state.release.release();
  writer.join();
  detacher.join();
  CHECK_FALSE(activeAfterDetach.load());
  CHECK_FALSE(state.timedOut.load());
  CHECK(state.calls.load() == 1);
  target.reset(); // No target access may survive the synchronous detach boundary.
  hub.log(LogLevel::Info, "after target release");
  auto replacement = TestLogger{};
  hub.setTargetLogger(&replacement);
  CHECK(
    replacement.messages
    == std::vector<LoggedMessage>{{LogLevel::Info, "after target release"}});
  hub.setTargetLogger(nullptr);
}

} // namespace tb
