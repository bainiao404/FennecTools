#include "declarative_js_runtime.h"

#include <QByteArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QString>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <thread>

#include "declarative_file_bridge.h"
#include "quickjs.h"
static_assert(sizeof(JSValue) == 16, "QuickJS JSValue ABI mismatch");

namespace fennec::negone {
namespace {

constexpr std::size_t kMemoryLimit = 16 * 1024 * 1024;
constexpr std::size_t kStackSize = 1024 * 1024;

class JsValue final {
public:
    JsValue(JSContext* ctx, JSValue value) : ctx_(ctx), value_(value) {}
    ~JsValue() { reset(); }
    JsValue(const JsValue&) = delete;
    JsValue& operator=(const JsValue&) = delete;
    JsValue(JsValue&& other) noexcept : ctx_(other.ctx_), value_(other.value_) {
        other.ctx_ = nullptr;
        other.value_ = JS_UNDEFINED;
    }
    JsValue& operator=(JsValue&& other) noexcept {
        if (this != &other) {
            reset();
            ctx_ = other.ctx_;
            value_ = other.value_;
            other.ctx_ = nullptr;
            other.value_ = JS_UNDEFINED;
        }
        return *this;
    }

    [[nodiscard]] JSValue get() const { return value_; }
    [[nodiscard]] bool is_exception() const { return JS_IsException(value_); }

    void reset() {
        if (!JS_IsException(value_) && JS_VALUE_HAS_REF_COUNT(value_)) {
            JS_FreeValue(ctx_, value_);
        }
        value_ = JS_UNDEFINED;
    }

private:
    JSContext* ctx_ = nullptr;
    JSValue value_ = JS_UNDEFINED;
};

QString exception_text(JSContext* ctx) {
    JsValue exception(ctx, JS_GetException(ctx));
    QString text;
    if (JS_IsError(exception.get())) {
        JsValue message(ctx, JS_GetPropertyStr(ctx, exception.get(), "message"));
        const char* raw = JS_ToCString(ctx, message.get());
        if (raw != nullptr) {
            text = QString::fromUtf8(raw);
            JS_FreeCString(ctx, raw);
        }
        if (text.isEmpty()) {
            JsValue stack(ctx, JS_GetPropertyStr(ctx, exception.get(), "stack"));
            const char* stack_raw = JS_ToCString(ctx, stack.get());
            if (stack_raw != nullptr) {
                text = QString::fromUtf8(stack_raw);
                JS_FreeCString(ctx, stack_raw);
            }
        }
    } else {
        const char* raw = JS_ToCString(ctx, exception.get());
        if (raw != nullptr) {
            text = QString::fromUtf8(raw);
            JS_FreeCString(ctx, raw);
        }
    }
    return text.isEmpty() ? QStringLiteral("脚本执行异常") : text;
}

JSValue file_read_text(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* bridge = static_cast<DeclarativeFileBridge*>(JS_GetContextOpaque(ctx));
    if (bridge == nullptr || argc < 1) return JS_NewString(ctx, "");
    size_t length = 0;
    const char* raw = JS_ToCStringLen(ctx, &length, argv[0]);
    if (raw == nullptr) return JS_NewString(ctx, "");
    const QString path = QString::fromUtf8(raw, static_cast<int>(length));
    JS_FreeCString(ctx, raw);
    const QByteArray text = bridge->readText(path).toUtf8();
    return JS_NewStringLen(ctx, text.constData(), static_cast<size_t>(text.size()));
}

JSValue file_write_text(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* bridge = static_cast<DeclarativeFileBridge*>(JS_GetContextOpaque(ctx));
    if (bridge == nullptr || argc < 2) return JS_NewBool(ctx, false);
    size_t path_length = 0;
    size_t text_length = 0;
    const char* path_raw = JS_ToCStringLen(ctx, &path_length, argv[0]);
    const char* text_raw = JS_ToCStringLen(ctx, &text_length, argv[1]);
    if (path_raw == nullptr || text_raw == nullptr) {
        if (path_raw != nullptr) JS_FreeCString(ctx, path_raw);
        if (text_raw != nullptr) JS_FreeCString(ctx, text_raw);
        return JS_NewBool(ctx, false);
    }
    const QString path = QString::fromUtf8(path_raw, static_cast<int>(path_length));
    const QString text = QString::fromUtf8(text_raw, static_cast<int>(text_length));
    JS_FreeCString(ctx, path_raw);
    JS_FreeCString(ctx, text_raw);
    return JS_NewBool(ctx, bridge->writeText(path, text));
}

JSValue file_last_error(JSContext* ctx, JSValueConst, int, JSValueConst*) {
    auto* bridge = static_cast<DeclarativeFileBridge*>(JS_GetContextOpaque(ctx));
    if (bridge == nullptr) return JS_NewString(ctx, "");
    const QByteArray error = bridge->lastError().toUtf8();
    return JS_NewStringLen(ctx, error.constData(), static_cast<size_t>(error.size()));
}

}  // namespace

struct DeclarativeJsRuntime::Impl {
    JSRuntime* runtime = nullptr;
    JSContext* context = nullptr;
    std::atomic<bool> timed_out{false};
    std::atomic<bool> finished{false};
    QString init_error;

    static int interrupt(JSContext*, void* opaque) {
        auto* self = static_cast<Impl*>(opaque);
        return self->timed_out.load(std::memory_order_relaxed) ? 1 : 0;
    }

    Impl() {
        runtime = JS_NewRuntime();
        if (runtime == nullptr) {
            init_error = QStringLiteral("QuickJS 运行时创建失败");
            return;
        }
        JS_SetMemoryLimit(runtime, kMemoryLimit);
        JS_SetMaxStackSize(runtime, kStackSize);
        context = JS_NewContext(runtime);
        if (context == nullptr) {
            init_error = QStringLiteral("QuickJS 上下文创建失败");
            JS_FreeRuntime(runtime);
            runtime = nullptr;
            return;
        }
        JS_SetInterruptHandler(runtime, &Impl::interrupt, this);
    }

    ~Impl() {
        if (context != nullptr) JS_FreeContext(context);
        if (runtime != nullptr) JS_FreeRuntime(runtime);
    }
};

DeclarativeJsRuntime::DeclarativeJsRuntime() : impl_(std::make_unique<Impl>()) {}

DeclarativeJsRuntime::~DeclarativeJsRuntime() = default;

DeclarativeJsRuntime::Result DeclarativeJsRuntime::render(
    const QString& script, const QJsonObject& context, int timeout_ms,
    DeclarativeFileBridge* files) {
    Result result;
    if (script.size() > 256 * 1024) {
        result.error = QStringLiteral("脚本超过 256KB 上限");
        return result;
    }
    if (timeout_ms < 10 || timeout_ms > 2000) timeout_ms = 150;
    if (impl_ == nullptr || impl_->context == nullptr) {
        result.error = impl_ != nullptr && !impl_->init_error.isEmpty()
                           ? impl_->init_error
                           : QStringLiteral("JS 引擎初始化失败");
        return result;
    }

    Impl& impl = *impl_;
    impl.timed_out.store(false, std::memory_order_relaxed);
    impl.finished.store(false, std::memory_order_relaxed);
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    std::thread watchdog([&impl, deadline]() {
        while (!impl.finished.load(std::memory_order_relaxed) &&
               std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        if (!impl.finished.load(std::memory_order_relaxed)) {
            impl.timed_out.store(true, std::memory_order_relaxed);
        }
    });

    JSContext* ctx = impl.context;
    JS_SetContextOpaque(ctx, files);

    const QByteArray source = script.toUtf8();
    const QByteArray script_name = script_path_.toUtf8();
    JsValue evaluated(ctx, JS_Eval(ctx, source.constData(),
                                   static_cast<size_t>(source.size()),
                                   script_name.constData(), JS_EVAL_TYPE_GLOBAL));
    bool failed = false;
    JsValue render_function(ctx, JS_UNDEFINED);
    JsValue context_value(ctx, JS_UNDEFINED);
    JsValue tree_value(ctx, JS_UNDEFINED);
    if (evaluated.is_exception()) {
        result.error = exception_text(ctx);
        failed = true;
    } else {
        JSValue global = JS_GetGlobalObject(ctx);
        JSValue render = JS_GetPropertyStr(ctx, global, "render");
        JS_FreeValue(ctx, global);
        render_function = JsValue(ctx, render);
        if (render_function.is_exception() ||
            !JS_IsFunction(ctx, render_function.get())) {
            result.error = render_function.is_exception()
                               ? exception_text(ctx)
                               : QStringLiteral("脚本未导出 render(ctx)");
            failed = true;
        }
    }

    if (!failed) {
        const QByteArray context_json =
            QJsonDocument(context).toJson(QJsonDocument::Compact);
        context_value = JsValue(
            ctx, JS_ParseJSON(ctx, context_json.constData(),
                              static_cast<size_t>(context_json.size()), "<ctx>"));
        if (context_value.is_exception()) {
            result.error = exception_text(ctx);
            failed = true;
        } else if (files != nullptr) {
            JSValue files_object = JS_NewObject(ctx);
            JS_SetPropertyStr(ctx, files_object, "readText",
                              JS_NewCFunction(ctx, file_read_text, "readText", 1));
            JS_SetPropertyStr(ctx, files_object, "writeText",
                              JS_NewCFunction(ctx, file_write_text, "writeText", 2));
            JS_SetPropertyStr(ctx, files_object, "lastError",
                              JS_NewCFunction(ctx, file_last_error, "lastError", 0));
            JS_SetPropertyStr(ctx, context_value.get(), "files", files_object);
        }
    }

    if (!failed) {
        JSValue argv[1] = {context_value.get()};
        tree_value =
            JsValue(ctx, JS_Call(ctx, render_function.get(), JS_UNDEFINED, 1, argv));
        if (tree_value.is_exception()) {
            result.error = exception_text(ctx);
            failed = true;
        }
    }

    if (!failed) {
        JsValue json(ctx, JS_JSONStringify(ctx, tree_value.get(), JS_UNDEFINED,
                                          JS_UNDEFINED));
        if (json.is_exception() || !JS_IsString(json.get())) {
            result.error =
                json.is_exception() ? exception_text(ctx)
                                    : QStringLiteral("render(ctx) 必须返回 JSON 对象");
            failed = true;
        } else {
            size_t length = 0;
            const char* raw = JS_ToCStringLen(ctx, &length, json.get());
            if (raw == nullptr) {
                result.error = QStringLiteral("无法读取脚本返回值");
                failed = true;
            } else {
                const QByteArray tree_json(raw, static_cast<int>(length));
                JS_FreeCString(ctx, raw);
                QJsonParseError parse_error{};
                const auto document =
                    QJsonDocument::fromJson(tree_json, &parse_error);
                if (parse_error.error != QJsonParseError::NoError ||
                    !document.isObject()) {
                    result.error = QStringLiteral("render(ctx) 必须返回 JSON 对象");
                    failed = true;
                } else {
                    result.tree = document.object();
                    result.ok = true;
                }
            }
        }
    }

    tree_value.reset();
    context_value.reset();
    render_function.reset();
    evaluated.reset();
    JS_SetContextOpaque(ctx, nullptr);

    impl.finished.store(true, std::memory_order_relaxed);
    if (watchdog.joinable()) watchdog.join();
    const bool timed_out = impl.timed_out.load(std::memory_order_relaxed);
    JS_RunGC(impl.runtime);
    if (timed_out && !result.ok) {
        result.ok = false;
        result.timed_out = true;
        result.error = QStringLiteral("脚本执行超时（>%1ms）").arg(timeout_ms);
    }
    return result;
}

}  // namespace fennec::negone
