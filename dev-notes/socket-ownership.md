## Socket Ownership

Generally a Socket belongs to a SocketPoll which holds it by `shared_ptr` via
`_pollSockets`.

A SocketPoll drops ownership of a Socket if:

+ SocketPoll::poll sees a Socket that reports isShutdown then SocketPoll
  removes it from `_pollSockets` and the socket object is destroyed.
+ Socket::handlePoll sets its SocketDisposition argument to setClosed() which
  follow the same behaviour as above.
+ Socket::handlePoll uses the SocketDisposition argument to setup transferring
  ownership of the Socket to something else. The preferred approach being via
  SocketDisposition::setTransfer to transfer ownership to another SocketPoll.

The expectation is that with Sockets owned by a SocketPoll then long-lived
references to Sockets elsewhere are held by `weak_ptr`.

## Socket Handlers

Sockets have SocketHandler's which the Socket hold by `shared_ptr`.
SocketHandlers derive from ProtocolHandlerInterface. If a SocketHandler
requires a reference back to the Socket it is handling then holding that by
`shared_ptr` creates a circular dependency problem, so typically a `weak_ptr` is
expected.

## SocketPoll

SocketPolls should have a single obvious owner. A SocketPoll should only be
created as owned by `shared_ptr` (enforced by clang-plugin) and additional
long-lived references to it held via `weak_ptr`.

## Thread Affinity

A DocumentBroker's state belongs to the thread of its poll. Only that thread
reads or changes it.

+ Another thread reaches the broker with DocumentBroker::setupTransfer, which
  moves a socket into the broker's poll and runs the given function there, or
  with DocumentBroker::addCallback, for work that has no socket. A callback
  holds the broker by `weak_ptr`, because a callback queued while the poll
  stops is never run.
+ `DocBrokersMutex` guards the map of brokers, not the members of a broker.
  Holding it does not make it safe to read a broker's state.
+ A function that uses the broker's state calls `ASSERT_CORRECT_THREAD()`. It
  asserts in debug builds and only logs "Incorrect thread affinity" in
  release builds. It checks nothing before the poll thread starts or after it
  ends.

common/ThreadRole.hpp lets clang check this at compile time. A member marked
`OWNED_BY(_pollThread)` can only be used in a function that calls
`ASSERT_CORRECT_THREAD()` or is marked `REQUIRES_THREAD(_pollThread)`.
`NO_THREAD_CHECK` marks a function that reads the state from another thread on
purpose, such as dumpState. Mark a new member of the broker's state
`OWNED_BY(_pollThread)`.
