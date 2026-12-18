#include "doctest/doctest.h"
#include <cstring>
#include "quickjs.h"
TEST_CASE("quickjs direct smoke") {
    JSRuntime* rt = JS_NewRuntime();
    REQUIRE(rt != nullptr);
    JSContext* ctx = JS_NewContext(rt);
    REQUIRE(ctx != nullptr);
    const char* src = "function render(ctx){ return {type:'text', text:'ok'}; }";
    JSValue v = JS_Eval(ctx, src, std::strlen(src), "x.js", JS_EVAL_TYPE_GLOBAL);
    CHECK_FALSE(JS_IsException(v));
    JS_FreeValue(ctx, v);
    JSValue g = JS_GetGlobalObject(ctx);
    JSValue r = JS_GetPropertyStr(ctx, g, "render");
    CHECK(JS_IsFunction(ctx, r));
    JS_FreeValue(ctx, g);
    JS_FreeValue(ctx, r);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}
