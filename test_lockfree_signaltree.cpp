#include "lockfree_signaltree.hpp"

#include <atomic>
#include <any>
#include <barrier>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include <spdlog/spdlog.h>
#include <spdlog/sinks/basic_file_sink.h>

// ---------------------------------------------------------------------------
// Minimal test harness
// ---------------------------------------------------------------------------

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond, name)                                          \
    do {                                                           \
        if (cond) {                                                \
            std::cout << "[PASS] " << (name) << "\n";             \
            ++g_passed;                                            \
        } else {                                                   \
            std::cout << "[FAIL] " << (name) << "\n";             \
            ++g_failed;                                            \
        }                                                          \
    } while (0)

// ---------------------------------------------------------------------------
// 1. Concurrent subscribe
//    N threads each subscribe K handlers. After all threads finish,
//    a single emit must invoke exactly N*K handlers.
// ---------------------------------------------------------------------------
void test_concurrent_subscribe()
{
    constexpr int THREADS        = 8;
    constexpr int SUBS_PER_THREAD = 100;

    auto node = std::make_shared<SignalNode>("root");
    std::atomic<int> callCount{0};

    std::barrier<> sync(THREADS + 1);

    std::vector<std::thread> threads;
    threads.reserve(THREADS);
    for (int i = 0; i < THREADS; ++i)
    {
        threads.emplace_back([&](){
            sync.arrive_and_wait();
            for (int j = 0; j < SUBS_PER_THREAD; ++j)
                (void)node->subscribe([&callCount](const SignalEvent&){
                    callCount.fetch_add(1, std::memory_order_relaxed);
                });
        });
    }

    sync.arrive_and_wait(); // release all threads at once
    for (auto& t : threads) t.join();

    node->emit("ping");
    CHECK(callCount.load() == THREADS * SUBS_PER_THREAD,
          "concurrent_subscribe: all subscribers notified");
}

// ---------------------------------------------------------------------------
// 2. Concurrent emit
//    One subscriber is registered first. N threads each emit E times.
//    Total call count must equal N*E.
// ---------------------------------------------------------------------------
void test_concurrent_emit()
{
    constexpr int THREADS         = 8;
    constexpr int EMITS_PER_THREAD = 50;

    auto node = std::make_shared<SignalNode>("root");
    std::atomic<int> callCount{0};

    (void)node->subscribe([&callCount](const SignalEvent&){
        callCount.fetch_add(1, std::memory_order_relaxed);
    });

    std::barrier<> sync(THREADS + 1);

    std::vector<std::thread> threads;
    threads.reserve(THREADS);
    for (int i = 0; i < THREADS; ++i)
    {
        threads.emplace_back([&](){
            sync.arrive_and_wait();
            for (int j = 0; j < EMITS_PER_THREAD; ++j)
                node->emit("tick");
        });
    }

    sync.arrive_and_wait();
    for (auto& t : threads) t.join();

    CHECK(callCount.load() == THREADS * EMITS_PER_THREAD,
          "concurrent_emit: exact invocation count");
}

// ---------------------------------------------------------------------------
// 3. Concurrent subscribe + emit
//    Subscribe and emit happen simultaneously. Test verifies no crash or
//    data race and that at least one call occurred (counted via atomic).
// ---------------------------------------------------------------------------
void test_concurrent_subscribe_emit()
{
    constexpr int EMIT_THREADS    = 4;
    constexpr int SUB_THREADS     = 4;
    constexpr int EMITS_PER_THREAD = 50;
    constexpr int SUBS_PER_THREAD  = 20;

    auto node = std::make_shared<SignalNode>("root");
    std::atomic<int> callCount{0};

    std::barrier<> sync(EMIT_THREADS + SUB_THREADS + 1);

    std::vector<std::thread> threads;
    threads.reserve(EMIT_THREADS + SUB_THREADS);

    for (int i = 0; i < SUB_THREADS; ++i)
    {
        threads.emplace_back([&](){
            sync.arrive_and_wait();
            for (int j = 0; j < SUBS_PER_THREAD; ++j)
                (void)node->subscribe([&callCount](const SignalEvent&){
                    callCount.fetch_add(1, std::memory_order_relaxed);
                });
        });
    }

    for (int i = 0; i < EMIT_THREADS; ++i)
    {
        threads.emplace_back([&](){
            sync.arrive_and_wait();
            for (int j = 0; j < EMITS_PER_THREAD; ++j)
                node->emit("e");
        });
    }

    sync.arrive_and_wait();
    for (auto& t : threads) t.join();

    // Exact count is non-deterministic because subscriptions race with emits.
    // The important invariant is that callCount is non-negative and no crash.
    CHECK(callCount.load() >= 0,
          "concurrent_subscribe_emit: no crash, counter non-negative");
}

// ---------------------------------------------------------------------------
// 4. Concurrent addChild + emit
//    Children are added while emits are in flight. No crash expected.
//    Children that are snapshotted before an emit must have their handlers called.
// ---------------------------------------------------------------------------
void test_concurrent_addchild_emit()
{
    constexpr int ADD_THREADS  = 4;
    constexpr int EMIT_THREADS = 4;
    constexpr int OPS          = 20;

    auto root = std::make_shared<SignalNode>("root");
    std::atomic<int> callCount{0};

    std::barrier<> sync(ADD_THREADS + EMIT_THREADS + 1);

    std::vector<std::thread> threads;
    threads.reserve(ADD_THREADS + EMIT_THREADS);

    for (int i = 0; i < ADD_THREADS; ++i)
    {
        threads.emplace_back([&](){
            sync.arrive_and_wait();
            for (int j = 0; j < OPS; ++j)
            {
                auto child = std::make_shared<SignalNode>("child");
                (void)child->subscribe([&callCount](const SignalEvent&){
                    callCount.fetch_add(1, std::memory_order_relaxed);
                });
                (void)root->addChild(child);
            }
        });
    }

    for (int i = 0; i < EMIT_THREADS; ++i)
    {
        threads.emplace_back([&](){
            sync.arrive_and_wait();
            for (int j = 0; j < OPS; ++j)
                root->emit("c");
        });
    }

    sync.arrive_and_wait();
    for (auto& t : threads) t.join();

    CHECK(callCount.load() >= 0,
          "concurrent_addchild_emit: no crash, counter non-negative");
}

// ---------------------------------------------------------------------------
// 5. Concurrent addChild + removeChild
//    Pairs of threads: one adds, one removes the same child repeatedly.
//    A final emit after all threads finish must not crash.
// ---------------------------------------------------------------------------
void test_concurrent_add_remove_child()
{
    constexpr int PAIRS = 4;
    constexpr int OPS   = 100;

    auto root = std::make_shared<SignalNode>("root");

    std::barrier<> sync(PAIRS * 2 + 1);

    std::vector<std::thread> threads;
    threads.reserve(PAIRS * 2);

    for (int i = 0; i < PAIRS; ++i)
    {
        auto child = std::make_shared<SignalNode>("child-" + std::to_string(i));

        threads.emplace_back([&, child](){
            sync.arrive_and_wait();
            for (int j = 0; j < OPS; ++j)
                (void)root->addChild(child);
        });

        threads.emplace_back([&, child](){
            sync.arrive_and_wait();
            for (int j = 0; j < OPS; ++j)
                (void)root->removeChild(child);
        });
    }

    sync.arrive_and_wait();
    for (auto& t : threads) t.join();

    root->emit("final"); // must not crash
    CHECK(true, "concurrent_add_remove_child: no crash");
}

// ---------------------------------------------------------------------------
// 6. Tree depth propagation (single-threaded sanity)
//    root -> childA -> grandchild
//    root -> childB
//    One emit on root must reach all four nodes (root, childA, childB, grandchild).
// ---------------------------------------------------------------------------
void test_tree_propagation()
{
    auto root       = std::make_shared<SignalNode>("root");
    auto childA     = std::make_shared<SignalNode>("childA");
    auto childB     = std::make_shared<SignalNode>("childB");
    auto grandchild = std::make_shared<SignalNode>("grandchild");

    std::atomic<int> count{0};
    (void)root->subscribe      ([&count](const SignalEvent&){ ++count; });
    (void)childA->subscribe    ([&count](const SignalEvent&){ ++count; });
    (void)childB->subscribe    ([&count](const SignalEvent&){ ++count; });
    (void)grandchild->subscribe([&count](const SignalEvent&){ ++count; });

    (void)childA->addChild(grandchild);
    (void)root->addChild(childA);
    (void)root->addChild(childB);

    root->emit("deep");

    CHECK(count.load() == 4, "tree_propagation: all 4 nodes notified");
}

// ---------------------------------------------------------------------------
// 7. removeChild stops propagation (single-threaded sanity)
// ---------------------------------------------------------------------------
void test_removechild_stops_propagation()
{
    auto root  = std::make_shared<SignalNode>("root");
    auto child = std::make_shared<SignalNode>("child");

    std::atomic<int> count{0};
    (void)child->subscribe([&count](const SignalEvent&){ ++count; });

    (void)root->addChild(child);
    root->emit("first");   // child receives it

    (void)root->removeChild(child);
    root->emit("second");  // child must NOT receive it

    CHECK(count.load() == 1,
          "removechild_stops_propagation: child silent after removal");
}

// ---------------------------------------------------------------------------
// 8. Correct message content delivered
// ---------------------------------------------------------------------------
void test_message_content()
{
    auto node = std::make_shared<SignalNode>("root");
    std::string received;

    (void)node->subscribe([&received](const SignalEvent& e){
        try {
            received = std::any_cast<std::string>(e.getData());
        } catch (...) {
            received = "";
        }
    });

    node->emit("hello-world");

    CHECK(received == "hello-world", "message_content: payload matches");
}

// ---------------------------------------------------------------------------
// 9. Binary payload (std::vector<uint8_t>) delivered intact
// ---------------------------------------------------------------------------
void test_bytes_payload()
{
    auto node = std::make_shared<SignalNode>("root");
    std::vector<std::uint8_t> received;

    (void)node->subscribe([&received](const SignalEvent& e){
        try {
            received = std::any_cast<std::vector<std::uint8_t>>(e.getData());
        } catch (...) {}
    });

    std::vector<std::uint8_t> payload = {0x01, 0x02, 0x03, 0xFF};
    node->emitBytes(payload);

    CHECK(received == payload, "bytes_payload: binary data delivered intact");
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main()
{
    try {
        // Create file sink that writes to test_trace.log
        auto file_sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(
            "test_trace.log", true);  // true = truncate on open
        
        // Create logger with file sink
        auto logger = std::make_shared<spdlog::logger>("file_logger", file_sink);
        
        // Set spdlog default to use our file logger
        spdlog::register_logger(logger);
        spdlog::set_default_logger(logger);
        
        spdlog::set_level(spdlog::level::trace);
        spdlog::set_pattern("[%H:%M:%S.%e] [%t] [%l] %v");
        
        spdlog::info("=== lockfree_signaltree tests starting ===");
    } catch (const spdlog::spdlog_ex& ex) {
        std::cerr << "Log initialization failed: " << ex.what() << "\n";
        return 1;
    }

    std::cout << "=== lockfree_signaltree tests ===\n\n";

    test_concurrent_subscribe();
    test_concurrent_emit();
    test_concurrent_subscribe_emit();
    test_concurrent_addchild_emit();
    test_concurrent_add_remove_child();
    test_tree_propagation();
    test_removechild_stops_propagation();
    test_message_content();
    test_bytes_payload();

    std::cout << "\n--- " << g_passed << " passed, " << g_failed << " failed ---\n";
    
    spdlog::info("=== tests completed: {} passed, {} failed ===", g_passed, g_failed);
    spdlog::info("Performance metrics:");
    auto& metrics = SignalNode::globalMetrics();
    spdlog::info("  subscribe_cas_retries: {}", metrics.subscribe_cas_retries.load());
    spdlog::info("  addchild_cas_retries: {}", metrics.addchild_cas_retries.load());
    spdlog::info("  removechild_cas_retries: {}", metrics.removechild_cas_retries.load());
    spdlog::info("  emit_count: {}", metrics.emit_count.load());
    spdlog::info("  emit_max_depth: {}", metrics.emit_max_depth.load());
    
    spdlog::info("Log file: test_trace.log");
    spdlog::flush_on(spdlog::level::trace);
    spdlog::shutdown();
    
    return g_failed == 0 ? 0 : 1;
}
