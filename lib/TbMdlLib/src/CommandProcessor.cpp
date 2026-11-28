/*
 Copyright (C) 2010 Kristian Duske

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

#include "mdl/CommandProcessor.h"

#include "base/Notifier.h"
#include "mdl/Command.h"
#include "mdl/TransactionScope.h"
#include "mdl/UndoableCommand.h"

#include "kd/contracts.h"
#include "kd/set_temp.h"
#include "kd/vector_utils.h"

#include <algorithm>
#include <limits>

namespace tb::mdl
{
namespace
{

template <typename Ignore, typename T, typename C>
void notifyCommandIfNotType(T& notifier, C& command)
{
  if (dynamic_cast<Ignore*>(&command) == nullptr)
  {
    notifier(command);
  }
}

class TransactionCommand : public UndoableCommand
{
private:
  std::vector<std::unique_ptr<UndoableCommand>> m_commands;

  Notifier<Command&>& m_commandDoNotifier;
  Notifier<Command&>& m_commandDoneNotifier;
  Notifier<UndoableCommand&>& m_commandUndoNotifier;
  Notifier<UndoableCommand&>& m_commandUndoneNotifier;

public:
  TransactionCommand(
    std::string name,
    std::vector<std::unique_ptr<UndoableCommand>> commands,
    Notifier<Command&>& i_commandDoNotifier,
    Notifier<Command&>& i_commandDoneNotifier,
    Notifier<UndoableCommand&>& i_commandUndoNotifier,
    Notifier<UndoableCommand&>& i_commandUndoneNotifier)
    : UndoableCommand(std::move(name), false)
    , m_commands{std::move(commands)}
    , m_commandDoNotifier{i_commandDoNotifier}
    , m_commandDoneNotifier{i_commandDoneNotifier}
    , m_commandUndoNotifier{i_commandUndoNotifier}
    , m_commandUndoneNotifier{i_commandUndoneNotifier}
  {
  }

  bool isModification() const override
  {
    return std::ranges::any_of(
      m_commands, [](const auto& command) { return command->isModification(); });
  }

  bool canExecuteInReadOnlyPreview() const override
  {
    return std::ranges::all_of(m_commands, [](const auto& command) {
      return command->canExecuteInReadOnlyPreview();
    });
  }

  bool canRetryFailedRedo() const override
  {
    return std::ranges::any_of(
      m_commands, [](const auto& command) { return command->canRetryFailedRedo(); });
  }

  bool canRetryFailedUndo() const override
  {
    return std::ranges::any_of(
      m_commands, [](const auto& command) { return command->canRetryFailedUndo(); });
  }

private:
  bool doPerformDo(Map& map) override
  {
    for (size_t i = 0; i < m_commands.size(); ++i)
    {
      auto& command = m_commands[i];
      notifyCommandIfNotType<TransactionCommand>(m_commandDoNotifier, *command);
      if (!command->performDo(map))
      {
        // Preserve the legacy invariant for commands without a fail-atomic
        // contract. Only an explicitly guarded failure may roll back/retry.
        contract_assert(command->canRetryFailedRedo());
        for (size_t j = i; j > 0; --j)
        {
          auto& previous = m_commands[j - 1];
          notifyCommandIfNotType<TransactionCommand>(m_commandUndoNotifier, *previous);
          contract_assert(previous->performUndo(map));
          notifyCommandIfNotType<TransactionCommand>(m_commandUndoneNotifier, *previous);
        }
        return false;
      }
      notifyCommandIfNotType<TransactionCommand>(m_commandDoneNotifier, *command);
    }
    return true;
  }

  bool doPerformUndo(Map& map) override
  {
    for (size_t i = m_commands.size(); i > 0; --i)
    {
      auto& command = m_commands[i - 1];
      notifyCommandIfNotType<TransactionCommand>(m_commandUndoNotifier, *command);
      if (!command->performUndo(map))
      {
        contract_assert(command->canRetryFailedUndo());
        for (size_t j = i; j < m_commands.size(); ++j)
        {
          auto& previous = m_commands[j];
          notifyCommandIfNotType<TransactionCommand>(m_commandDoNotifier, *previous);
          contract_assert(previous->performDo(map));
          notifyCommandIfNotType<TransactionCommand>(m_commandDoneNotifier, *previous);
        }
        return false;
      }
      notifyCommandIfNotType<TransactionCommand>(m_commandUndoneNotifier, *command);
    }
    return true;
  }

  bool doCollateWith(UndoableCommand& other) override
  {
    if (auto* transactionCommand = dynamic_cast<TransactionCommand*>(&other))
    {
      if (m_commands.empty())
      {
        m_commands = std::move(transactionCommand->m_commands);
        return true;
      }
      if (transactionCommand->m_commands.empty())
      {
        return true;
      }

      auto it = std::begin(transactionCommand->m_commands);
      if (m_commands.back()->collateWith(**it))
      {
        std::move(
          std::next(it),
          std::end(transactionCommand->m_commands),
          std::back_inserter(m_commands));
        return true;
      }
    }

    return false;
  }
};

} // namespace

struct CommandProcessor::TransactionState
{
  std::string name;
  TransactionScope scope;
  std::vector<std::unique_ptr<UndoableCommand>> commands;

  TransactionState(std::string i_name, const TransactionScope i_scope)
    : name{std::move(i_name)}
    , scope{i_scope}
  {
  }
};

struct CommandProcessor::SubmitAndStoreResult
{
  bool commandResult;
  bool commandStored;

  SubmitAndStoreResult(bool i_commandResult, const bool i_commandStored)
    : commandResult{i_commandResult}
    , commandStored{i_commandStored}
  {
  }
};

CommandProcessor::CommandProcessor(
  Map& map, const std::chrono::milliseconds collationInterval)
  : m_map{map}
  , m_isCollationEnabled{true}
  , m_collationInterval{collationInterval}
  , m_lastCommandTimestamp{std::chrono::time_point<std::chrono::system_clock>{}}
{
}

CommandProcessor::~CommandProcessor() = default;

bool CommandProcessor::isCollationEnabled() const
{
  return m_isCollationEnabled;
}

void CommandProcessor::setIsCollationEnabled(const bool isCollationEnabled)
{
  m_isCollationEnabled = isCollationEnabled;
}

bool CommandProcessor::canUndo() const
{
  return m_transactionStack.empty() && !m_undoStack.empty();
}

bool CommandProcessor::canRedo() const
{
  return m_transactionStack.empty() && !m_redoStack.empty();
}

const std::string* CommandProcessor::undoCommandName() const
{
  return canUndo() ? &m_undoStack.back()->name() : nullptr;
}

const std::string* CommandProcessor::redoCommandName() const
{
  return canRedo() ? &m_redoStack.back()->name() : nullptr;
}

void CommandProcessor::startTransaction(std::string name, const TransactionScope scope)
{
  if (m_transactionStack.empty())
  {
    contract_pre(m_outerTransactionGeneration < std::numeric_limits<uint64_t>::max());
    ++m_outerTransactionGeneration;
  }
  m_transactionStack.emplace_back(std::move(name), scope);
}

void CommandProcessor::commitTransaction()
{
  contract_pre(!m_transactionStack.empty());

  createAndStoreTransaction();
}

void CommandProcessor::rollbackTransaction()
{
  contract_pre(!m_transactionStack.empty());

  auto& transaction = m_transactionStack.back();
  if (!transaction.commands.empty())
  {
    const auto name =
      !transaction.name.empty() ? transaction.name : transaction.commands.front()->name();
    const auto isModification = std::ranges::any_of(
      transaction.commands,
      [](const auto& command) { return command->isModification(); });

    for (auto it = std::rbegin(transaction.commands),
              end = std::rend(transaction.commands);
         it != end;
         ++it)
    {
      undoCommand(**it);
    }
    transaction.commands.clear();

    transactionUndoneNotifier(name, isCurrentDocumentStateObservable(), isModification);
  }
}

bool CommandProcessor::isTransactionActive() const
{
  return !m_transactionStack.empty();
}

uint64_t CommandProcessor::transactionGeneration() const
{
  return m_outerTransactionGeneration;
}

std::optional<uint64_t> CommandProcessor::outerTransactionId() const
{
  return m_transactionStack.empty() ? std::nullopt
                                    : std::optional{m_outerTransactionGeneration};
}
std::optional<uint64_t> CommandProcessor::outerLongRunningTransactionId() const
{
  return !m_transactionStack.empty()
             && m_transactionStack.front().scope == TransactionScope::LongRunning
           ? outerTransactionId()
           : std::nullopt;
}
size_t CommandProcessor::transactionDepth() const
{
  return m_transactionStack.size();
}

bool CommandProcessor::isCurrentDocumentStateObservable() const
{
  return m_transactionStack.size() < 2
         || m_transactionStack[m_transactionStack.size() - 2].scope
              == TransactionScope::LongRunning;
}

bool CommandProcessor::execute(std::unique_ptr<Command> command)
{
  const auto result = executeCommand(*command);
  if (result)
  {
    m_undoStack.clear();
    clearRedoStack();
  }
  return result;
}

bool CommandProcessor::executeAndStore(std::unique_ptr<UndoableCommand> command)
{
  return executeAndStoreCommand(std::move(command), true).commandResult;
}

bool CommandProcessor::undo()
{
  if (m_retryNotificationCommand)
  {
    return false;
  }
  contract_pre(m_transactionStack.empty());
  contract_pre(!m_undoStack.empty());

  auto command = popFromUndoStack();
  auto deferredDestruction = std::unique_ptr<UndoableCommand>{};
  const auto notificationScope =
    kdl::set_temp{m_retryNotificationCommand, static_cast<UndoableCommand*>(nullptr)};
  const auto keepAliveScope =
    kdl::set_temp{m_retryNotificationKeepAlive, &deferredDestruction};
  const auto result = undoCommand(*command, [&] {
    if (command->canRetryFailedUndo())
    {
      m_retryNotificationCommand = command.get();
      assertResult(pushToUndoStack(std::move(command), false));
    }
  });
  if (result)
  {
    const auto commandName = command->name();
    const auto isModification = command->isModification();

    pushToRedoStack(std::move(command));
    transactionUndoneNotifier(
      commandName, isCurrentDocumentStateObservable(), isModification);
  }
  return result;
}

bool CommandProcessor::redo()
{
  // A failure observer may inspect/clear history, but must not replay it recursively.
  if (m_retryNotificationCommand)
  {
    return false;
  }
  contract_pre(m_transactionStack.empty());
  contract_pre(!m_redoStack.empty());

  auto command = popFromRedoStack();
  auto deferredDestruction = std::unique_ptr<UndoableCommand>{};
  // Reset the borrowed guard pointers before destroying a deferred command, even on
  // unwind.
  const auto notificationScope =
    kdl::set_temp{m_retryNotificationCommand, static_cast<UndoableCommand*>(nullptr)};
  const auto keepAliveScope =
    kdl::set_temp{m_retryNotificationKeepAlive, &deferredDestruction};
  const auto result = executeCommand(*command, [&] {
    if (command->canRetryFailedRedo())
    {
      m_retryNotificationCommand = command.get();
      pushToRedoStack(std::move(command));
    }
  });
  if (result)
  {
    assertResult(pushToUndoStack(std::move(command), false));
  }
  return result;
}

void CommandProcessor::clearStack(std::vector<std::unique_ptr<UndoableCommand>>& stack)
{
  if (m_retryNotificationCommand)
  {
    const auto it = std::ranges::find_if(stack, [&](const auto& command) {
      return command.get() == m_retryNotificationCommand;
    });
    if (it != stack.end())
    {
      contract_pre(m_retryNotificationKeepAlive);
      contract_pre(!*m_retryNotificationKeepAlive);
      *m_retryNotificationKeepAlive = std::move(*it);
    }
  }
  stack.clear();
}

void CommandProcessor::clearRedoStack()
{
  clearStack(m_redoStack);
}

void CommandProcessor::clear()
{
  contract_pre(m_transactionStack.empty());

  clearStack(m_undoStack);
  clearRedoStack();
  m_lastCommandTimestamp = std::chrono::time_point<std::chrono::system_clock>();
}

CommandProcessor::SubmitAndStoreResult CommandProcessor::executeAndStoreCommand(
  std::unique_ptr<UndoableCommand> command, const bool collate)
{
  const auto commandResult = executeCommand(*command);
  if (!commandResult)
  {
    return {false, false};
  }

  const auto commandStored = storeCommand(std::move(command), collate);
  clearRedoStack();
  return {true, commandStored};
}

bool CommandProcessor::executeCommand(
  Command& command, const std::function<void()>& beforeFailureNotification)
{
  notifyCommandIfNotType<TransactionCommand>(commandDoNotifier, command);
  const auto result = command.performDo(m_map);
  if (result)
  {
    notifyCommandIfNotType<TransactionCommand>(commandDoneNotifier, command);
    if (m_transactionStack.empty())
    {
      transactionDoneNotifier(
        command.name(), isCurrentDocumentStateObservable(), command.isModification());
    }
  }
  else
  {
    if (beforeFailureNotification)
    {
      beforeFailureNotification();
    }
    // A guarded transaction failure is observable at its restored outer boundary.
    commandDoFailedNotifier(command);
  }
  return result;
}

bool CommandProcessor::undoCommand(
  UndoableCommand& command, const std::function<void()>& beforeFailureNotification)
{
  notifyCommandIfNotType<TransactionCommand>(commandUndoNotifier, command);
  const auto result = command.performUndo(m_map);
  if (result)
  {
    notifyCommandIfNotType<TransactionCommand>(commandUndoneNotifier, command);
  }
  else
  {
    if (beforeFailureNotification)
    {
      beforeFailureNotification();
    }
    commandUndoFailedNotifier(command);
  }
  return result;
}

bool CommandProcessor::storeCommand(
  std::unique_ptr<UndoableCommand> command, const bool collate)
{
  if (m_transactionStack.empty())
  {
    return pushToUndoStack(std::move(command), collate);
  }
  else
  {
    return pushTransactionCommand(std::move(command), collate);
  }
}

bool CommandProcessor::pushTransactionCommand(
  std::unique_ptr<UndoableCommand> command, const bool collate)
{
  contract_pre(!m_transactionStack.empty());

  auto& transaction = m_transactionStack.back();
  if (!transaction.commands.empty())
  {
    auto& lastCommand = transaction.commands.back();
    if (collate && lastCommand->collateWith(*command))
    {
      // the command is not stored because it was collated with its predecessor
      return false;
    }
  }
  transaction.commands.push_back(std::move(command));
  return true;
}

void CommandProcessor::createAndStoreTransaction()
{
  contract_pre(!m_transactionStack.empty());

  auto transaction = kdl::vec_pop_back(m_transactionStack);
  if (!transaction.commands.empty())
  {
    if (transaction.name.empty())
    {
      transaction.name = transaction.commands.front()->name();
    }
    auto command = createTransaction(transaction.name, std::move(transaction.commands));
    const auto isModification = command->isModification();

    if (m_transactionStack.empty())
    {
      pushToUndoStack(std::move(command), true);
    }
    else
    {
      pushTransactionCommand(std::move(command), true);
    }
    transactionDoneNotifier(
      transaction.name, isCurrentDocumentStateObservable(), isModification);
  }
}

std::unique_ptr<UndoableCommand> CommandProcessor::createTransaction(
  std::string name, std::vector<std::unique_ptr<UndoableCommand>> commands)
{
  return std::make_unique<TransactionCommand>(
    std::move(name),
    std::move(commands),
    commandDoNotifier,
    commandDoneNotifier,
    commandUndoNotifier,
    commandUndoneNotifier);
}

bool CommandProcessor::pushToUndoStack(
  std::unique_ptr<UndoableCommand> command, const bool collate)
{
  contract_pre(m_transactionStack.empty());

  const auto timestamp = std::chrono::system_clock::now();
  const auto setLastCommandTimestamp = kdl::set_later{m_lastCommandTimestamp, timestamp};

  if (collatable(collate, timestamp))
  {
    auto& lastCommand = m_undoStack.back();
    if (lastCommand->collateWith(*command))
    {
      return false;
    }
  }

  m_undoStack.push_back(std::move(command));
  return true;
}

std::unique_ptr<UndoableCommand> CommandProcessor::popFromUndoStack()
{
  contract_pre(m_transactionStack.empty());
  contract_pre(!m_undoStack.empty());

  return kdl::vec_pop_back(m_undoStack);
}

bool CommandProcessor::collatable(
  const bool collate, const std::chrono::system_clock::time_point timestamp) const
{
  return m_isCollationEnabled && collate && !m_undoStack.empty()
         && timestamp - m_lastCommandTimestamp <= m_collationInterval;
}

void CommandProcessor::pushToRedoStack(std::unique_ptr<UndoableCommand> command)
{
  contract_pre(m_transactionStack.empty());

  m_redoStack.push_back(std::move(command));
}

std::unique_ptr<UndoableCommand> CommandProcessor::popFromRedoStack()
{
  contract_pre(m_transactionStack.empty());
  contract_pre(!m_redoStack.empty());

  return kdl::vec_pop_back(m_redoStack);
}

} // namespace tb::mdl
