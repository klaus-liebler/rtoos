// SPDX-License-Identifier: MIT
//
// open62541 on the board (STM32H743 or STM32H563, GCC 16, -Os): flash and heap of an OPC UA server with
// the address space of the FCU firmware (apps/net: Objects/FCU with six variables read through
// callbacks), and the heap one client session costs.
//
// open62541 is the amalgamation (open62541.c/.h, performance_comparisons/opcua/build_open62541.py)
// for UA_ARCHITECTURE_LWIP without lwIP: this file supplies the EventLoop and the TCP connection
// manager the default configuration asks for. The connection manager is an in-memory pipe, so a
// scripted client (Hello, OpenSecureChannel None, CreateSession, ActivateSession, Read,
// CreateSubscription, CreateMonitoredItems) drives the real server code - and the linker keeps
// every service the binary protocol can reach.
//
// Heap: malloc/calloc/realloc/free are wrapped (-Wl,--wrap=...) and counted with their requested
// sizes; newlib's allocator gets a static arena through a wrapped _sbrk (rto5s itself never
// allocates and its _sbrk refuses). Reported: bytes in use and peak after each step.
//
// The console ends with "O6 RESULT: PASS" (emulation/run.py --result "O6 RESULT").
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <span>

#include <sys/time.h>

#include "open62541.h"

#include "board/fcu.hpp"
#include "rtos/port/cortex_m/cycle_counter.hpp"

using rtos::port::cortex_m::CycleCounter;

// ---------------------------------------------------------------------------
// Heap accounting
// ---------------------------------------------------------------------------

namespace {
#ifdef PERFCMP_O6_ARENA_ADDRESS
// UA_NAMESPACE_ZERO=FULL fits neither the flash nor the RAM of the STM32H743: that image only
// runs in Renode (o6_full_heap.resc: flash and memory behind the chip's), to count the heap.
// Building its namespace 0 also needs more stack than the 128 KB DTCM holds (the generated
// node functions overflowed it): it runs on a stack at the end of the added memory.
constexpr std::size_t big_stack_bytes = 2 * 1024 * 1024;
std::span<std::byte> arena{reinterpret_cast<std::byte*>(PERFCMP_O6_ARENA_ADDRESS),
                           PERFCMP_O6_ARENA_KB * 1024 - big_stack_bytes};
std::byte* const big_stack = reinterpret_cast<std::byte*>(PERFCMP_O6_ARENA_ADDRESS) + PERFCMP_O6_ARENA_KB * 1024 -
                             big_stack_bytes;
#else
alignas(8) std::array<std::byte, 384 * 1024> arena;
#endif
std::size_t arena_used = 0;
std::size_t heap_now = 0;
std::size_t heap_peak = 0;
std::size_t heap_allocs = 0;  // successful malloc/calloc/realloc calls
constexpr std::size_t header = 8;  // keeps the 8-byte alignment of newlib's blocks
}  // namespace

extern "C" {
void* __real_malloc(std::size_t);
void __real_free(void*);

void* __wrap__sbrk(std::ptrdiff_t increment) {
    if (increment < 0 || arena_used + static_cast<std::size_t>(increment) > arena.size()) {
        return reinterpret_cast<void*>(-1);
    }
    void* p = arena.data() + arena_used;
    arena_used += static_cast<std::size_t>(increment);
    return p;
}

void* __wrap_malloc(std::size_t n) {
    auto* p = static_cast<std::byte*>(__real_malloc(n + header));
    if (p == nullptr) {
        return nullptr;
    }
    std::memcpy(p, &n, sizeof n);
    heap_now += n;
    heap_peak = heap_now > heap_peak ? heap_now : heap_peak;
    ++heap_allocs;
    return p + header;
}

void __wrap_free(void* q) {
    if (q == nullptr) {
        return;
    }
    auto* p = static_cast<std::byte*>(q) - header;
    std::size_t n;
    std::memcpy(&n, p, sizeof n);
    heap_now -= n;
    __real_free(p);
}

void* __wrap_calloc(std::size_t count, std::size_t size) {
    const std::size_t n = count * size;
    void* p = __wrap_malloc(n);
    if (p != nullptr) {
        std::memset(p, 0, n);
    }
    return p;
}

void* __wrap_realloc(void* q, std::size_t n) {
    if (q == nullptr) {
        return __wrap_malloc(n);
    }
    std::size_t old;
    std::memcpy(&old, static_cast<std::byte*>(q) - header, sizeof old);
    void* p = __wrap_malloc(n);
    if (p != nullptr) {
        std::memcpy(p, q, old < n ? old : n);
        __wrap_free(q);
    }
    return p;
}

// no kernel in this image: the vector table names its handlers
void SVC_Handler() noexcept {}
void PendSV_Handler() noexcept {}
void SysTick_Handler() noexcept {}

// open62541's POSIX clock (UA_DateTime_now...) reads clock_gettime: DWT time since start.
int clock_gettime(clockid_t, struct timespec* ts) {
    static std::uint64_t cycles = 0;
    static std::uint32_t last = 0;
    const std::uint32_t now = CycleCounter::now();
    cycles += now - last;
    last = now;
    const std::uint64_t ns = cycles * 1000 / (board::sysclk_hz / 1'000'000);  // core clock
    ts->tv_sec = static_cast<time_t>(1'800'000'000 + ns / 1'000'000'000);
    ts->tv_nsec = static_cast<long>(ns % 1'000'000'000);
    return 0;
}
// UA_DateTime_now() reads gettimeofday(): the same clock (newlib's nosys stub would fail)
int _gettimeofday(struct timeval* tv, void*) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    tv->tv_sec = ts.tv_sec;
    tv->tv_usec = ts.tv_nsec / 1000;
    return 0;
}
}

namespace {

void print_heap(const char* step) {
    board::print("O6 heap ");
    board::print(step);
    board::print(": in use ");
    board::print_dec(static_cast<std::uint32_t>(heap_now));
    board::print(" B, peak ");
    board::print_dec(static_cast<std::uint32_t>(heap_peak));
    board::print(" B, allocations ");
    board::print_dec(static_cast<std::uint32_t>(heap_allocs));
    board::print("\n");
    board::flush();
}

[[noreturn]] void fail(const char* what, UA_StatusCode code = 0) {
    board::print("O6 failed: ");
    board::print(what);
    board::print(" 0x");
    board::print_hex(code);
    board::print("\nO6 RESULT: FAIL\n");
    board::flush();
    for (;;) {
    }
}

// ---------------------------------------------------------------------------
// Logger that drops everything (rto5s' server has its own journal; no printf in either image)
// ---------------------------------------------------------------------------

void log_nothing(void*, UA_LogLevel, UA_LogCategory, const char*, va_list) {}
UA_Logger null_logger{&log_nothing, nullptr, nullptr};

// ---------------------------------------------------------------------------
// EventLoop: timers and delayed callbacks are kept in small tables and run by run()
// ---------------------------------------------------------------------------

struct Timer {
    UA_Callback cb = nullptr;
    void* application = nullptr;
    void* data = nullptr;
    UA_UInt64 id = 0;
};

struct Loop {
    UA_EventLoop el{};
    std::array<Timer, 16> timers{};
    UA_UInt64 next_id = 1;
    UA_DelayedCallback* delayed = nullptr;
};
Loop loop;

void set_state(UA_EventLoop* el, UA_EventLoopState s) { *const_cast<UA_EventLoopState*>(&el->state) = s; }

UA_StatusCode el_start(UA_EventLoop* el) {
    set_state(el, UA_EVENTLOOPSTATE_STARTED);
    for (UA_EventSource* es = el->eventSources; es != nullptr; es = es->next) {
        if (es->start != nullptr) {
            es->start(es);
        }
    }
    return UA_STATUSCODE_GOOD;
}
void el_stop(UA_EventLoop* el) { set_state(el, UA_EVENTLOOPSTATE_STOPPED); }
UA_StatusCode el_free(UA_EventLoop*) { return UA_STATUSCODE_GOOD; }
UA_StatusCode el_run(UA_EventLoop*, UA_UInt32) {
    while (UA_DelayedCallback* dc = loop.delayed) {
        loop.delayed = dc->next;
        if (dc->callback != nullptr) {
            dc->callback(dc->application, dc->context);
        }
    }
    return UA_STATUSCODE_GOOD;
}
void el_cancel(UA_EventLoop*) {}
UA_DateTime el_now(UA_EventLoop*) { return UA_DateTime_now(); }
UA_DateTime el_now_monotonic(UA_EventLoop*) { return UA_DateTime_nowMonotonic(); }
UA_Int64 el_utc_offset(UA_EventLoop*) { return 0; }
UA_DateTime el_next_timer(UA_EventLoop*) { return UA_INT64_MAX; }
UA_StatusCode el_add_timer(UA_EventLoop*, UA_Callback cb, void* application, void* data, UA_Double, UA_DateTime*,
                           UA_TimerPolicy, UA_UInt64* timer_id) {
    for (Timer& t : loop.timers) {
        if (t.id == 0) {
            t = {cb, application, data, loop.next_id++};
            if (timer_id != nullptr) {
                *timer_id = t.id;
            }
            return UA_STATUSCODE_GOOD;
        }
    }
    return UA_STATUSCODE_BADOUTOFMEMORY;
}
UA_StatusCode el_modify_timer(UA_EventLoop*, UA_UInt64, UA_Double, UA_DateTime*, UA_TimerPolicy) {
    return UA_STATUSCODE_GOOD;
}
void el_remove_timer(UA_EventLoop*, UA_UInt64 id) {
    for (Timer& t : loop.timers) {
        if (t.id == id) {
            t = {};
        }
    }
}
void el_add_delayed(UA_EventLoop*, UA_DelayedCallback* dc) {
    dc->next = loop.delayed;
    loop.delayed = dc;
}
void el_remove_delayed(UA_EventLoop*, UA_DelayedCallback* dc) {
    for (UA_DelayedCallback** p = &loop.delayed; *p != nullptr; p = &(*p)->next) {
        if (*p == dc) {
            *p = dc->next;
            return;
        }
    }
}
UA_StatusCode el_register(UA_EventLoop* el, UA_EventSource* es) {
    es->eventLoop = el;
    es->next = el->eventSources;
    el->eventSources = es;
    es->state = UA_EVENTSOURCESTATE_STOPPED;
    if (el->state == UA_EVENTLOOPSTATE_STARTED && es->start != nullptr) {
        es->start(es);
    }
    return UA_STATUSCODE_GOOD;
}
UA_StatusCode el_deregister(UA_EventLoop* el, UA_EventSource* es) {
    for (UA_EventSource** p = &el->eventSources; *p != nullptr; p = &(*p)->next) {
        if (*p == es) {
            *p = es->next;
            break;
        }
    }
    return UA_STATUSCODE_GOOD;
}
void el_lock(UA_EventLoop*) {}

// ---------------------------------------------------------------------------
// TCP connection manager: an in-memory pipe to the scripted client
// ---------------------------------------------------------------------------

struct Pipe {
    UA_ConnectionManager cm{};
    UA_ConnectionManager_connectionCallback callback = nullptr;
    void* application = nullptr;
    void* listen_context = nullptr;
    void* client_context = nullptr;
    std::array<UA_Byte, 8192> response{};
    std::size_t response_size = 0;
};
Pipe tcp;
UA_ConnectionManager udp{};  // registered like the default configuration does, never used

constexpr uintptr_t listen_id = 1;
constexpr uintptr_t client_id = 2;

UA_StatusCode es_start(UA_EventSource* es) {
    es->state = UA_EVENTSOURCESTATE_STARTED;
    return UA_STATUSCODE_GOOD;
}
void es_stop(UA_EventSource* es) { es->state = UA_EVENTSOURCESTATE_STOPPED; }
UA_StatusCode es_free(UA_EventSource*) { return UA_STATUSCODE_GOOD; }

UA_StatusCode cm_open(UA_ConnectionManager* cm, const UA_KeyValueMap*, void* application, void* context,
                      UA_ConnectionManager_connectionCallback callback) {
    if (cm != &tcp.cm) {
        return UA_STATUSCODE_BADNOTSUPPORTED;
    }
    tcp.callback = callback;
    tcp.application = application;
    tcp.listen_context = context;
    UA_KeyValueMap none = UA_KEYVALUEMAP_NULL;
    callback(cm, listen_id, application, &tcp.listen_context, UA_CONNECTIONSTATE_ESTABLISHED, &none,
             UA_BYTESTRING_NULL);
    return UA_STATUSCODE_GOOD;
}
UA_StatusCode cm_send(UA_ConnectionManager*, uintptr_t, const UA_KeyValueMap*, UA_ByteString* buf) {
    const std::size_t n = buf->length < tcp.response.size() ? buf->length : tcp.response.size();
    std::memcpy(tcp.response.data(), buf->data, n);
    tcp.response_size = n;
    UA_ByteString_clear(buf);
    return UA_STATUSCODE_GOOD;
}
UA_StatusCode cm_close(UA_ConnectionManager*, uintptr_t) { return UA_STATUSCODE_GOOD; }
UA_StatusCode cm_alloc(UA_ConnectionManager*, uintptr_t, UA_ByteString* buf, std::size_t size) {
    return UA_ByteString_allocBuffer(buf, size);
}
void cm_free(UA_ConnectionManager*, uintptr_t, UA_ByteString* buf) { UA_ByteString_clear(buf); }

void init_cm(UA_ConnectionManager& cm, const char* name, const char* protocol) {
    cm.eventSource.eventSourceType = UA_EVENTSOURCETYPE_CONNECTIONMANAGER;
    cm.eventSource.name = UA_STRING(const_cast<char*>(name));
    cm.eventSource.start = &es_start;
    cm.eventSource.stop = &es_stop;
    cm.eventSource.free = &es_free;
    cm.protocol = UA_STRING(const_cast<char*>(protocol));
    cm.openConnection = &cm_open;
    cm.sendWithConnection = &cm_send;
    cm.closeConnection = &cm_close;
    cm.allocNetworkBuffer = &cm_alloc;
    cm.freeNetworkBuffer = &cm_free;
}

}  // namespace

// What UA_ServerConfig_setDefault asks the lwIP architecture for.
extern "C" UA_EventLoop* UA_EventLoop_new_LWIP(const UA_Logger* logger, UA_EventLoopConfiguration*) {
    UA_EventLoop& el = loop.el;
    el.logger = logger;
    el.start = &el_start;
    el.stop = &el_stop;
    el.free = &el_free;
    el.run = &el_run;
    el.cancel = &el_cancel;
    el.dateTime_now = &el_now;
    el.dateTime_nowMonotonic = &el_now_monotonic;
    el.dateTime_localTimeUtcOffset = &el_utc_offset;
    el.nextTimer = &el_next_timer;
    el.addTimer = &el_add_timer;
    el.modifyTimer = &el_modify_timer;
    el.removeTimer = &el_remove_timer;
    el.addDelayedCallback = &el_add_delayed;
    el.removeDelayedCallback = &el_remove_delayed;
    el.registerEventSource = &el_register;
    el.deregisterEventSource = &el_deregister;
    el.lock = &el_lock;
    el.unlock = &el_lock;
    return &el;
}
extern "C" UA_ConnectionManager* UA_ConnectionManager_new_LWIP_TCP(const UA_String) {
    init_cm(tcp.cm, "tcp connection manager", "tcp");
    return &tcp.cm;
}
extern "C" UA_ConnectionManager* UA_ConnectionManager_new_LWIP_UDP(const UA_String) {
    init_cm(udp, "udp connection manager", "udp");
    return &udp;
}

namespace {

// ---------------------------------------------------------------------------
// Address space of apps/net: Objects/FCU with Led (UInt16, rw) and five read-only counters
// ---------------------------------------------------------------------------

std::array<UA_UInt32, 6> registers{};

UA_StatusCode read_register(UA_Server*, const UA_NodeId*, void*, const UA_NodeId*, void* context, UA_Boolean,
                            const UA_NumericRange*, UA_DataValue* value) {
    const auto index = reinterpret_cast<uintptr_t>(context);
    if (index == 1) {
        UA_UInt32 v = registers[index];
        UA_Variant_setScalarCopy(&value->value, &v, &UA_TYPES[UA_TYPES_UINT32]);
    } else {
        UA_UInt16 v = static_cast<UA_UInt16>(registers[index]);
        UA_Variant_setScalarCopy(&value->value, &v, &UA_TYPES[UA_TYPES_UINT16]);
    }
    value->hasValue = true;
    return UA_STATUSCODE_GOOD;
}

UA_StatusCode write_register(UA_Server*, const UA_NodeId*, void*, const UA_NodeId*, void* context,
                             const UA_NumericRange*, const UA_DataValue* value) {
    if (!UA_Variant_hasScalarType(&value->value, &UA_TYPES[UA_TYPES_UINT16])) {
        return UA_STATUSCODE_BADTYPEMISMATCH;
    }
    registers[reinterpret_cast<uintptr_t>(context)] = *static_cast<UA_UInt16*>(value->value.data);
    return UA_STATUSCODE_GOOD;
}

void add_address_space(UA_Server* server) {
    UA_ObjectAttributes folder = UA_ObjectAttributes_default;
    folder.displayName = UA_LOCALIZEDTEXT(const_cast<char*>("en-US"), const_cast<char*>("FCU"));
    UA_StatusCode rc = UA_Server_addObjectNode(server, UA_NODEID_NUMERIC(1, 1000), UA_NODEID_NUMERIC(0, UA_NS0ID_OBJECTSFOLDER),
                                               UA_NODEID_NUMERIC(0, UA_NS0ID_ORGANIZES), UA_QUALIFIEDNAME(1, const_cast<char*>("FCU")),
                                               UA_NODEID_NUMERIC(0, UA_NS0ID_FOLDERTYPE), folder, nullptr, nullptr);
    if (rc != UA_STATUSCODE_GOOD) {
        fail("add FCU", rc);
    }
    struct Var {
        UA_UInt32 id;
        const char* name;
        bool writable;
    };
    constexpr std::array<Var, 6> vars{{{5000, "Led", true},
                                       {5001, "Uptime", false},
                                       {5002, "WebSocketClients", false},
                                       {5003, "HttpsRequests", false},
                                       {5004, "ModbusRequests", false},
                                       {5005, "OpcUaMessages", false}}};
    for (std::size_t i = 0; i < vars.size(); ++i) {
        UA_VariableAttributes attr = UA_VariableAttributes_default;
        attr.displayName = UA_LOCALIZEDTEXT(const_cast<char*>("en-US"), const_cast<char*>(vars[i].name));
        attr.dataType = UA_TYPES[i == 1 ? UA_TYPES_UINT32 : UA_TYPES_UINT16].typeId;
        attr.accessLevel = UA_ACCESSLEVELMASK_READ | (vars[i].writable ? UA_ACCESSLEVELMASK_WRITE : 0);
        UA_CallbackValueSource source{&read_register, vars[i].writable ? &write_register : nullptr};
        rc = UA_Server_addCallbackValueSourceVariableNode(
            server, UA_NODEID_NUMERIC(1, vars[i].id), UA_NODEID_NUMERIC(1, 1000), UA_NODEID_NUMERIC(0, UA_NS0ID_HASCOMPONENT),
            UA_QUALIFIEDNAME(1, const_cast<char*>(vars[i].name)), UA_NODEID_NUMERIC(0, UA_NS0ID_BASEDATAVARIABLETYPE), attr,
            source, reinterpret_cast<void*>(i), nullptr);
        if (rc != UA_STATUSCODE_GOOD) {
            fail("add variable", rc);
        }
    }
}

// ---------------------------------------------------------------------------
// Scripted client: builds UA TCP messages around binary-encoded request bodies
// ---------------------------------------------------------------------------

struct Writer {
    std::array<UA_Byte, 2048> buf{};
    std::size_t n = 0;
    void bytes(const void* p, std::size_t k) {
        std::memcpy(buf.data() + n, p, k);
        n += k;
    }
    void u32(UA_UInt32 v) { bytes(&v, 4); }
    void string(const char* s) {
        if (s == nullptr) {
            u32(0xFFFFFFFFu);
            return;
        }
        const auto len = static_cast<UA_UInt32>(std::strlen(s));
        u32(len);
        bytes(s, len);
    }
    void encoded(const void* p, const UA_DataType* type) {
        UA_ByteString out = UA_BYTESTRING_NULL;
        if (UA_encodeBinary(p, type, &out, nullptr) != UA_STATUSCODE_GOOD) {
            fail("encode");
        }
        bytes(out.data, out.length);
        UA_ByteString_clear(&out);
    }
    void finish() {  // message size at offset 4
        const auto size = static_cast<UA_UInt32>(n);
        std::memcpy(buf.data() + 4, &size, 4);
    }
};

UA_UInt32 channel_id = 0;
UA_UInt32 token_id = 0;
UA_UInt32 sequence = 1;
UA_UInt32 request_id = 1;
UA_NodeId auth_token = UA_NODEID_NULL;

void deliver(Writer& w) {
    w.finish();
    tcp.response_size = 0;
    UA_ByteString msg{w.n, w.buf.data()};
    UA_KeyValueMap none = UA_KEYVALUEMAP_NULL;
    tcp.callback(&tcp.cm, client_id, tcp.application, &tcp.client_context, UA_CONNECTIONSTATE_ESTABLISHED, &none, msg);
    loop.el.run(&loop.el, 0);
    if (tcp.response_size < 8 || std::memcmp(tcp.response.data(), "ERR", 3) == 0) {
        fail("no response");
    }
}

/// Decode the response body behind `offset` (after the type NodeId) into `out`.
void decode_response(std::size_t offset, void* out, const UA_DataType* type) {
    UA_ByteString body{tcp.response_size - offset, tcp.response.data() + offset};
    // skip the encoding NodeId (four-byte numeric form: 0x01, ns, id16)
    body.data += 4;
    body.length -= 4;
    if (body.length >= 20 && tcp.response[offset + 1] == 0 && tcp.response[offset + 2] == 0x8D &&
        tcp.response[offset + 3] == 0x01) {  // ServiceFault (i=397): its ResponseHeader.serviceResult
        UA_UInt32 result;
        std::memcpy(&result, body.data + 12, 4);
        fail("service fault", result);
    }
    const UA_StatusCode rc = UA_decodeBinary(&body, out, type, nullptr);
    if (rc != UA_STATUSCODE_GOOD) {
        board::print("O6 response:");
        for (std::size_t i = 0; i < 40 && i < tcp.response_size; ++i) {
            board::print(" ");
            board::print_hex(tcp.response[i]);
        }
        board::print("\n");
        fail("decode", rc);
    }
}

void request_header(UA_RequestHeader& h) {
    UA_RequestHeader_init(&h);
    h.authenticationToken = auth_token;
    h.timestamp = UA_DateTime_now();
    h.requestHandle = request_id;
    h.timeoutHint = 10000;
}

template <class Request>
void send_msg(const Request& req, const UA_DataType* type, UA_UInt32 encoding_id) {
    Writer w;
    w.bytes("MSGF", 4);
    w.u32(0);
    w.u32(channel_id);
    w.u32(token_id);
    w.u32(++sequence);
    w.u32(++request_id);
    const UA_NodeId enc = UA_NODEID_NUMERIC(0, encoding_id);
    w.encoded(&enc, &UA_TYPES[UA_TYPES_NODEID]);
    w.encoded(&req, type);
    deliver(w);
}

constexpr std::size_t msg_body = 24;  // MSG header 8 + channel 4 + token 4 + sequence 8

void client_session() {
    // Hello
    Writer hel;
    hel.bytes("HELF", 4);
    hel.u32(0);
    hel.u32(0);       // protocol version
    hel.u32(8192);    // receive buffer (rto5s: one 8 KiB message buffer per connection)
    hel.u32(8192);    // send buffer
    hel.u32(0);       // max message size
    hel.u32(0);       // max chunk count
    hel.string("opc.tcp://fcu.local:4840");
    UA_KeyValueMap none = UA_KEYVALUEMAP_NULL;
    tcp.client_context = tcp.listen_context;  // accepted connections inherit the listener's context
    tcp.callback(&tcp.cm, client_id, tcp.application, &tcp.client_context, UA_CONNECTIONSTATE_ESTABLISHED, &none,
                 UA_BYTESTRING_NULL);
    deliver(hel);
    if (std::memcmp(tcp.response.data(), "ACKF", 4) != 0) {
        fail("hello");
    }
    print_heap("after Hello");

    // OpenSecureChannel, SecurityPolicy None
    UA_OpenSecureChannelRequest opn;
    UA_OpenSecureChannelRequest_init(&opn);
    request_header(opn.requestHeader);
    opn.requestType = UA_SECURITYTOKENREQUESTTYPE_ISSUE;
    opn.securityMode = UA_MESSAGESECURITYMODE_NONE;
    opn.requestedLifetime = 600000;
    Writer w;
    w.bytes("OPNF", 4);
    w.u32(0);
    w.u32(0);  // secure channel id
    w.string("http://opcfoundation.org/UA/SecurityPolicy#None");
    w.string(nullptr);  // sender certificate
    w.string(nullptr);  // receiver thumbprint
    w.u32(sequence);
    w.u32(request_id);
    const UA_NodeId enc = UA_NODEID_NUMERIC(0, UA_NS0ID_OPENSECURECHANNELREQUEST_ENCODING_DEFAULTBINARY);
    w.encoded(&enc, &UA_TYPES[UA_TYPES_NODEID]);
    w.encoded(&opn, &UA_TYPES[UA_TYPES_OPENSECURECHANNELREQUEST]);
    deliver(w);
    if (std::memcmp(tcp.response.data(), "OPNF", 4) != 0) {
        fail("open secure channel");
    }
    // OPN response: header 8 + channel 4 + policy string + two null strings + sequence 8
    std::size_t off = 12;
    UA_UInt32 len;
    std::memcpy(&len, tcp.response.data() + off, 4);
    off += 4 + len + 4 + 4 + 8;
    UA_OpenSecureChannelResponse opn_r;
    decode_response(off, &opn_r, &UA_TYPES[UA_TYPES_OPENSECURECHANNELRESPONSE]);
    channel_id = opn_r.securityToken.channelId;
    token_id = opn_r.securityToken.tokenId;
    UA_OpenSecureChannelResponse_clear(&opn_r);
    print_heap("after OpenSecureChannel");

    // CreateSession
    UA_CreateSessionRequest cs;
    UA_CreateSessionRequest_init(&cs);
    request_header(cs.requestHeader);
    cs.endpointUrl = UA_STRING(const_cast<char*>("opc.tcp://fcu.local:4840"));
    cs.sessionName = UA_STRING(const_cast<char*>("perfcmp"));
    cs.requestedSessionTimeout = 60000;
    cs.maxResponseMessageSize = 0;
    send_msg(cs, &UA_TYPES[UA_TYPES_CREATESESSIONREQUEST], UA_NS0ID_CREATESESSIONREQUEST_ENCODING_DEFAULTBINARY);
    UA_CreateSessionResponse cs_r;
    decode_response(msg_body, &cs_r, &UA_TYPES[UA_TYPES_CREATESESSIONRESPONSE]);
    if (cs_r.responseHeader.serviceResult != UA_STATUSCODE_GOOD) {
        fail("create session", cs_r.responseHeader.serviceResult);
    }
    UA_NodeId_copy(&cs_r.authenticationToken, &auth_token);
    UA_String policy = UA_STRING_NULL;
    for (std::size_t e = 0; e < cs_r.serverEndpointsSize && policy.length == 0; ++e) {
        const UA_EndpointDescription& ep = cs_r.serverEndpoints[e];
        for (std::size_t t = 0; t < ep.userIdentityTokensSize; ++t) {
            if (ep.userIdentityTokens[t].tokenType == UA_USERTOKENTYPE_ANONYMOUS) {
                UA_String_copy(&ep.userIdentityTokens[t].policyId, &policy);
                break;
            }
        }
    }
    UA_CreateSessionResponse_clear(&cs_r);

    // ActivateSession, anonymous
    UA_ActivateSessionRequest as;
    UA_ActivateSessionRequest_init(&as);
    request_header(as.requestHeader);
    UA_AnonymousIdentityToken anonymous;
    UA_AnonymousIdentityToken_init(&anonymous);
    anonymous.policyId = policy;
    UA_ExtensionObject_setValue(&as.userIdentityToken, &anonymous, &UA_TYPES[UA_TYPES_ANONYMOUSIDENTITYTOKEN]);
    send_msg(as, &UA_TYPES[UA_TYPES_ACTIVATESESSIONREQUEST], UA_NS0ID_ACTIVATESESSIONREQUEST_ENCODING_DEFAULTBINARY);
    UA_ActivateSessionResponse as_r;
    decode_response(msg_body, &as_r, &UA_TYPES[UA_TYPES_ACTIVATESESSIONRESPONSE]);
    if (as_r.responseHeader.serviceResult != UA_STATUSCODE_GOOD) {
        fail("activate session", as_r.responseHeader.serviceResult);
    }
    UA_ActivateSessionResponse_clear(&as_r);
    UA_String_clear(&policy);
    print_heap("after ActivateSession");

    // Read the six FCU variables
    std::array<UA_ReadValueId, 6> ids{};
    for (std::size_t i = 0; i < ids.size(); ++i) {
        UA_ReadValueId_init(&ids[i]);
        ids[i].nodeId = UA_NODEID_NUMERIC(1, static_cast<UA_UInt32>(5000 + i));
        ids[i].attributeId = UA_ATTRIBUTEID_VALUE;
    }
    UA_ReadRequest rd;
    UA_ReadRequest_init(&rd);
    request_header(rd.requestHeader);
    rd.nodesToRead = ids.data();
    rd.nodesToReadSize = ids.size();
    send_msg(rd, &UA_TYPES[UA_TYPES_READREQUEST], UA_NS0ID_READREQUEST_ENCODING_DEFAULTBINARY);
    UA_ReadResponse rd_r;
    decode_response(msg_body, &rd_r, &UA_TYPES[UA_TYPES_READRESPONSE]);
    if (rd_r.resultsSize != ids.size() || rd_r.results[0].status != UA_STATUSCODE_GOOD) {
        fail("read", rd_r.resultsSize ? rd_r.results[0].status : 0);
    }
    UA_ReadResponse_clear(&rd_r);
    print_heap("after Read");

    // Subscription with the six variables as monitored items
    UA_CreateSubscriptionRequest sub;
    UA_CreateSubscriptionRequest_init(&sub);
    request_header(sub.requestHeader);
    sub.requestedPublishingInterval = 500;
    sub.requestedLifetimeCount = 600;
    sub.requestedMaxKeepAliveCount = 20;
    sub.publishingEnabled = true;
    send_msg(sub, &UA_TYPES[UA_TYPES_CREATESUBSCRIPTIONREQUEST], UA_NS0ID_CREATESUBSCRIPTIONREQUEST_ENCODING_DEFAULTBINARY);
    UA_CreateSubscriptionResponse sub_r;
    decode_response(msg_body, &sub_r, &UA_TYPES[UA_TYPES_CREATESUBSCRIPTIONRESPONSE]);
    if (sub_r.responseHeader.serviceResult != UA_STATUSCODE_GOOD) {
        fail("create subscription", sub_r.responseHeader.serviceResult);
    }
    const UA_UInt32 subscription = sub_r.subscriptionId;
    UA_CreateSubscriptionResponse_clear(&sub_r);

    std::array<UA_MonitoredItemCreateRequest, 6> items{};
    for (std::size_t i = 0; i < items.size(); ++i) {
        UA_MonitoredItemCreateRequest_init(&items[i]);
        items[i].itemToMonitor = ids[i];
        items[i].monitoringMode = UA_MONITORINGMODE_REPORTING;
        items[i].requestedParameters.clientHandle = static_cast<UA_UInt32>(i + 1);
        items[i].requestedParameters.samplingInterval = 250;
        items[i].requestedParameters.queueSize = 4;
        items[i].requestedParameters.discardOldest = true;
    }
    UA_CreateMonitoredItemsRequest mi;
    UA_CreateMonitoredItemsRequest_init(&mi);
    request_header(mi.requestHeader);
    mi.subscriptionId = subscription;
    mi.timestampsToReturn = UA_TIMESTAMPSTORETURN_BOTH;
    mi.itemsToCreate = items.data();
    mi.itemsToCreateSize = items.size();
    send_msg(mi, &UA_TYPES[UA_TYPES_CREATEMONITOREDITEMSREQUEST],
             UA_NS0ID_CREATEMONITOREDITEMSREQUEST_ENCODING_DEFAULTBINARY);
    UA_CreateMonitoredItemsResponse mi_r;
    decode_response(msg_body, &mi_r, &UA_TYPES[UA_TYPES_CREATEMONITOREDITEMSRESPONSE]);
    if (mi_r.resultsSize != items.size() || mi_r.results[0].statusCode != UA_STATUSCODE_GOOD) {
        fail("create monitored items", mi_r.resultsSize ? mi_r.results[0].statusCode : 0);
    }
    UA_CreateMonitoredItemsResponse_clear(&mi_r);
    print_heap("after subscription with 6 monitored items");
}

}  // namespace

void run();

#ifdef PERFCMP_O6_ARENA_ADDRESS
// run() on big_stack (painted, to report how much of it was used)
[[gnu::noinline]] void run_on_big_stack() {
    std::memset(big_stack, 0xA5, big_stack_bytes);
    void* const top = big_stack + big_stack_bytes;
    asm volatile(
        "mov r4, sp\n"
        "mov sp, %0\n"
        "blx %1\n"
        "mov sp, r4\n"
        :
        : "r"(top), "r"(&run)
        : "r0", "r1", "r2", "r3", "r4", "r12", "lr", "memory", "cc");
}
#endif

int main() {
    board::init();
    CycleCounter::enable();
#ifdef PERFCMP_O6_ARENA_ADDRESS
    run_on_big_stack();
#else
    run();
#endif
}

void run() {
    board::print("\nopen62541 footprint\n");
    board::print("O6 version: " UA_OPEN62541_VERSION "\n");

    UA_ServerConfig config;
    std::memset(&config, 0, sizeof config);
    config.logging = &null_logger;
    UA_StatusCode rc = UA_ServerConfig_setDefault(&config);
    if (rc != UA_STATUSCODE_GOOD) {
        fail("config", rc);
    }
    print_heap("after UA_ServerConfig_setDefault");
    UA_Server* server = UA_Server_newWithConfig(&config);
    if (server == nullptr) {
        fail("UA_Server_newWithConfig");
    }
    print_heap("after UA_Server_newWithConfig (namespace 0)");
    add_address_space(server);
    print_heap("after the FCU address space");
    rc = UA_Server_run_startup(server);
    if (rc != UA_STATUSCODE_GOOD) {
        fail("UA_Server_run_startup", rc);
    }
    (void)UA_Server_run_iterate(server, false);
    print_heap("after UA_Server_run_startup");
    const std::size_t idle = heap_now;
    client_session();
    board::print("O6 heap per client session: ");
    board::print_dec(static_cast<std::uint32_t>(heap_now - idle));
    board::print(" B\n");
    board::print("O6 arena (sbrk) used: ");
    board::print_dec(static_cast<std::uint32_t>(arena_used));
    board::print(" B\n");
#ifdef PERFCMP_O6_ARENA_ADDRESS
    std::size_t untouched = 0;
    while (untouched < big_stack_bytes && big_stack[untouched] == std::byte{0xA5}) {
        ++untouched;
    }
    board::print("O6 stack used: ");
    board::print_dec(static_cast<std::uint32_t>(big_stack_bytes - untouched));
    board::print(" B\n");
#endif
    board::print("O6 RESULT: PASS\n");
    board::flush();
    for (;;) {
        (void)UA_Server_run_iterate(server, false);
    }
}
