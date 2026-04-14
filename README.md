# lockfree_signaltree

A header-only, lock-free signal/event tree in C++20.

`SignalNode` forms a tree of event sources. Calling `emit()` on a node invokes all subscribers on that node and then propagates the event down to every child node recursively. The handler list and child list of each node are stored as atomically swapped `shared_ptr`s (the *copy-on-write* idiom), so concurrent subscribing, tree mutations, and emitting are all safe without any mutex.

## Design

| Operation | Strategy |
|---|---|
| `subscribe` / `addChild` / `removeChild` | CAS loop: copy the current vector into a new allocation, mutate it, swap via `compare_exchange_weak` |
| `emit` | Snapshot the handler list and child list with a single `load(acquire)` each; iterate the snapshot — never touches the live atomic |
| Memory | Old vectors are released automatically when the last `shared_ptr` to them drops |

Because emitters always work on a snapshot, a concurrent `subscribe` or `addChild` never invalidates an in-progress traversal.

## Features

- **Lock-free**: No mutexes; uses atomic compare-and-swap (CAS) and copy-on-write
- **Handler disconnection**: Subscribe returns a `SubscriptionHandle` that can be used to unsubscribe
- **Generic event data**: Events carry `std::any` payload — strings, integers, containers, raw bytes, or any custom type
- **Binary payload**: Built-in `emitBytes()` convenience overload for `std::vector<std::uint8_t>`
- **State inspection**: Query handler count, child count, and node names
- **Optional naming**: Nodes generate automatic names if not provided
- **Performance tracking**: Global metrics for CAS retries, emit count, and tree depth
- **Comprehensive tracing**: All operations logged via spdlog at trace level

## Requirements

- C++20 (`std::atomic<std::shared_ptr<T>>` requires C++20)
- CMake ≥ 3.10
- spdlog ≥ 1.12 (for tracing/logging)
- A POSIX threads implementation (used only by the test executable)

## Usage

`lockfree_signaltree.hpp` is a single self-contained, header-only library. Include it directly:

```cpp
#include "lockfree_signaltree.hpp"
```

### Quick example

```cpp
#include "lockfree_signaltree.hpp"
#include <iostream>

int main()
{
    auto root  = std::make_shared<SignalNode>("root");
    auto child = std::make_shared<SignalNode>("child");

    (void)root->addChild(child);

    auto handle = root->subscribe([](const SignalEvent& e){
        try {
            auto msg = std::any_cast<std::string>(e.getData());
            std::cout << "root got: " << msg << "\n";
        } catch (...) {}
    });

    (void)child->subscribe([](const SignalEvent& e){
        try {
            auto msg = std::any_cast<std::string>(e.getData());
            std::cout << "child got: " << msg << "\n";
        } catch (...) {}
    });

    root->emit("hello");  // Sends string
    // root got: hello
    // child got: hello

    (void)root->unsubscribe(handle);  // Disconnect the first handler
    root->emit("world");        // Only child hears this
    // child got: world
}
```

## API Reference

### SignalNode Construction

```cpp
// Construct with explicit name
explicit SignalNode(std::optional<std::string> name = std::nullopt);

// Examples:
auto node1 = std::make_shared<SignalNode>("my-node");      // named "my-node"
auto node2 = std::make_shared<SignalNode>();              // auto-named "node_0", "node_1", etc.
auto node3 = std::make_shared<SignalNode>(std::nullopt);   // auto-named
```

### Event Subscription

```cpp
using Handler = std::function<void(const SignalEvent&)>;

// Subscribe a handler; returns a handle for later disconnection
SubscriptionHandle subscribe(Handler handler);

// Unsubscribe using the returned handle
bool unsubscribe(const SubscriptionHandle& handle);
```

**Example:**
```cpp
auto node = std::make_shared<SignalNode>("events");

auto handle = node->subscribe([](const SignalEvent& e) {
    auto data = std::any_cast<std::string>(e.getData());
    std::cout << data << "\n";
});

// Later: disconnect this handler
(void)node->unsubscribe(handle);  // returns true if found and removed
```

### Event Emission

```cpp
// Emit with a string message
void emit(const std::string& message = "");

// Emit with arbitrary data
void emitAny(const std::any& data);

// Emit with raw bytes
void emitBytes(std::vector<std::uint8_t> bytes);
```

**Example:**
```cpp
node->emit("hello");                                    // String message
node->emitAny(std::any(42));                            // Integer
node->emitAny(std::any(3.14));                          // Double
node->emitAny(std::any(std::vector<int>{1,2,3}));       // Container
node->emitBytes({0x01, 0x02, 0x03, 0xFF});              // Raw bytes
```

Handlers receive the payload via `SignalEvent::getData()` as `std::any`. Use `std::any_cast<T>` to extract:

```cpp
node->subscribe([](const SignalEvent& e) {
    if (e.getData().type() == typeid(std::vector<std::uint8_t>)) {
        auto& bytes = std::any_cast<const std::vector<std::uint8_t>&>(e.getData());
        // process bytes...
    }
});
```

### SignalEvent Helpers

```cpp
// Access raw payload as std::any
const std::any& getData() const;

// Runtime type metadata
DataType getDataType() const;
const std::type_info& getRealType() const;

// Convert scalar numeric payloads to raw bytes
std::vector<std::byte> toBytes() const;
```

Notes:
- `toBytes()` supports scalar numeric types (`char`, integer widths, `float`, `double`).
- For container payloads (for example `std::vector<std::uint8_t>`), use `getData()` with `std::any_cast`.

### Tree Operations

```cpp
// Add a child node
bool addChild(std::shared_ptr<SignalNode> child);

// Remove a child node
bool removeChild(const std::shared_ptr<SignalNode>& child);
```

### State Inspection

```cpp
// Get the current number of subscribed handlers
size_t getHandlerCount() const;

// Get the current number of child nodes
size_t getChildCount() const;

// Get a snapshot of current handlers (for testing/debugging)
std::vector<std::pair<uint64_t, Handler>> getHandlers() const;

// Get a snapshot of current child nodes (for testing/debugging)
std::vector<std::shared_ptr<SignalNode>> getChildren() const;

// Get the node's name
const std::string& getName() const;
```

**Example:**
```cpp
auto node = std::make_shared<SignalNode>("metrics");
(void)node->subscribe([](const SignalEvent&) {});
(void)node->subscribe([](const SignalEvent&) {});

std::cout << node->getHandlerCount() << "\n";  // prints: 2
std::cout << node->getName() << "\n";          // prints: metrics
```

### Performance Metrics

```cpp
// Access global performance metrics
static PerformanceMetrics& globalMetrics();

// PerformanceMetrics structure:
struct PerformanceMetrics {
    std::atomic<uint64_t> subscribe_cas_retries;    // CAS retries in subscribe()
    std::atomic<uint64_t> addchild_cas_retries;     // CAS retries in addChild()
    std::atomic<uint64_t> removechild_cas_retries;  // CAS retries in removeChild()
    std::atomic<uint64_t> emit_count;               // Total emits
    std::atomic<uint64_t> emit_max_depth;           // Maximum tree depth reached
};
```

**Example:**
```cpp
auto& metrics = SignalNode::globalMetrics();
std::cout << "Total emits: " << metrics.emit_count.load() << "\n";
std::cout << "Max depth: " << metrics.emit_max_depth.load() << "\n";
std::cout << "Subscribe retries: " << metrics.subscribe_cas_retries.load() << "\n";
```

## Tracing & Logging

Every public function in `SignalNode` is instrumented with spdlog trace-level logging. This includes:

- **Constructor**: Node name on creation
- **subscribe**: Entry point, handler ID assigned, successful registration with updated handler count
- **unsubscribe**: Lookup, "not found" messages, confirmed removal with remaining count
- **addChild**: Parent/child names, successful addition with updated child count
- **removeChild**: Entry, "not found" messages, confirmed removal with remaining count
- **emit**: Node name, handler count, number of children to propagate to, recursion depth

### Enabling trace output

By default, spdlog logs at INFO level (no traces). To enable trace-level output in your code:

```cpp
#include "lockfree_signaltree.hpp"
#include <spdlog/spdlog.h>

int main()
{
    // Enable trace logging
    spdlog::set_level(spdlog::level::trace);
    spdlog::set_pattern("[%H:%M:%S.%e] [%t] [%l] %v");

    auto root = std::make_shared<SignalNode>("root");
    auto handle = root->subscribe([](const SignalEvent& e) { 
        try {
            auto msg = std::any_cast<std::string>(e.getData());
            std::cout << "Got: " << msg << "\n";
        } catch (...) {}
    });
    root->emit("hello");
    (void)root->unsubscribe(handle);
    
    // Trace output:
    // [HH:MM:SS.ms] [thread_id] [trace] [SignalNode] constructed: 'root'
    // [HH:MM:SS.ms] [thread_id] [trace] [SignalNode::subscribe] node='root'
    // [HH:MM:SS.ms] [thread_id] [trace] [SignalNode::subscribe] node='root' handler registered (total=1)
    // [HH:MM:SS.ms] [thread_id] [trace] [SignalNode::emit] node='root' handlers=1
    // [HH:MM:SS.ms] [thread_id] [trace] [SignalNode::emit] node='root' propagating to 0 child(ren)
    // [HH:MM:SS.ms] [thread_id] [trace] [SignalNode::unsubscribe] node='root' handler_id=1
    // [HH:MM:SS.ms] [thread_id] [trace] [SignalNode::unsubscribe] node='root' handler_id=1 removed (remaining=0)
}
```

The trace information is useful for debugging concurrent behavior, monitoring CAS retry rates, and understanding event propagation patterns.

## Building & testing
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target test_lockfree_signaltree
./build/test_lockfree_signaltree
```

The test executable configures spdlog with a file sink and writes trace output to `test_trace.log`.

Run via CTest after a full build:

```bash
cmake --build build
ctest --test-dir build --output-on-failure
```

### Test coverage

| Test | Description |
|---|---|
| `concurrent_subscribe` | 8 threads subscribe simultaneously; single emit must call all handlers |
| `concurrent_emit` | 8 threads emit simultaneously; invocation count must be exact |
| `concurrent_subscribe_emit` | Subscribe and emit race — no crash, counter consistent |
| `concurrent_addchild_emit` | Children added mid-flight — no crash |
| `concurrent_add_remove_child` | addChild / removeChild race — no crash, final emit safe |
| `tree_propagation` | root → child → grandchild; all 4 nodes notified |
| `removechild_stops_propagation` | Removed child receives no further events |
| `message_content` | Payload string arrives intact |
| `bytes_payload` | `std::vector<std::uint8_t>` payload arrives intact |

## Notes

- Mutating operations are `[[nodiscard]]`; consume or explicitly discard return values.
- `addChild(...)` returns `true` when a child is appended successfully.
- `removeChild(...)` returns `false` when the child is not found.
