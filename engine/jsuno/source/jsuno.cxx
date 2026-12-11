/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <quickjs.h>

#if defined __linux__ || defined __APPLE__
#include <pthread.h>
#elif defined _WIN32
#include <prewin.h>
#include <postwin.h>
#endif

#include <com/sun/star/beans/XIntrospectionAccess.hpp>
#include <com/sun/star/container/XEnumeration.hpp>
#include <com/sun/star/container/XHierarchicalNameAccess.hpp>
#include <com/sun/star/lang/DisposedException.hpp>
#include <com/sun/star/lang/XTypeProvider.hpp>
#include <cpo/reflection/InvocationTargetException.hpp>
#include <cpo/reflection/XCompoundTypeDescription.hpp>
#include <cpo/reflection/XConstantTypeDescription.hpp>
#include <cpo/reflection/XConstantsTypeDescription.hpp>
#include <cpo/reflection/XServiceConstructorDescription.hpp>
#include <cpo/reflection/XServiceTypeDescription2.hpp>
#include <cpo/reflection/XStructTypeDescription.hpp>
#include <cpo/reflection/XTypeDescription.hpp>
#include <com/sun/star/script/Invocation.hpp>
#include <com/sun/star/script/InvocationAdapterFactory.hpp>
#include <com/sun/star/script/InvocationInfo.hpp>
#include <com/sun/star/script/XInvocation.hpp>
#include <com/sun/star/script/XInvocation2.hpp>
#include <com/sun/star/script/XInvocationAdapterFactory.hpp>
#include <cpo/uno/Any.hxx>
#include <cpo/uno/Reference.hxx>
#include <cpo/uno/RuntimeException.hpp>
#include <cpo/uno/XComponentContext.hpp>
#include <cpo/uno/XInterface.hpp>
#include <cpo/uno/genfunc.hxx>
#include <comphelper/json.hxx>
#include <comphelper/legacyunoapinotice.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/scopeguard.hxx>
#include <cool.hpp>
#include <cppuhelper/exc_hlp.hxx>
#include <cppuhelper/implbase.hxx>
#include <jsuno/detail/dllapi.hxx>
#include <jsuno/jsuno.hxx>
#include <tools/json_writer.hxx>
#include <o3tl/any.hxx>
#include <o3tl/safeint.hxx>
#include <o3tl/string_view.hxx>
#include <o3tl/unreachable.hxx>
#include <rtl/character.hxx>
#include <rtl/strbuf.hxx>
#include <rtl/ustrbuf.hxx>
#include <rtl/ustring.hxx>
#include <sal/log.hxx>
#include <sal/types.h>
#include <sfx2/kit/helper.hxx>
#include <typelib/typedescription.h>
#include <typelib/typedescription.hxx>
#include <vcl/kit.hxx>
#include <vcl/svapp.hxx>
#include <uno/data.h>

namespace
{
struct JsException
{
};

class AtomRef
{
public:
    AtomRef(JSRuntime* rt)
        : rt_(rt)
        , atom_(JS_ATOM_NULL)
    {
    }

    AtomRef(JSContext* ctx, JSAtom atom)
        : rt_(JS_GetRuntime(ctx))
        , atom_(atom)
    {
    }

    ~AtomRef() { JS_FreeAtomRT(rt_, atom_); }

    AtomRef& operator=(JSAtom atom)
    {
        std::swap(atom_, atom);
        JS_FreeAtomRT(rt_, atom);
        return *this;
    }

    operator JSAtom() const { return atom_; }

private:
    AtomRef(AtomRef const&) = delete;
    AtomRef(AtomRef&&) = delete;
    void operator=(AtomRef const&) = delete;
    void operator=(AtomRef&&) = delete;

    JSRuntime* rt_;
    JSAtom atom_;
};

class ValueRef
{
public:
    ValueRef(JSContext* ctx, JSValue val = JS_UNINITIALIZED)
        : ctx_(ctx)
        , val_(val)
    {
    }

    ValueRef(ValueRef&& ref)
        : ctx_(ref.ctx_)
        , val_(ref.val_)
    {
        ref.val_ = JS_UNINITIALIZED;
    }

    ~ValueRef() { JS_FreeValue(ctx_, val_); }

    ValueRef& operator=(ValueRef&& ref)
    {
        assert(ctx_ == ref.ctx_);
        JS_FreeValue(ctx_, val_);
        val_ = ref.val_;
        ref.val_ = JS_UNINITIALIZED;
        return *this;
    }

    ValueRef& operator=(JSValue val)
    {
        JS_FreeValue(ctx_, val_);
        val_ = val;
        return *this;
    }

    operator JSValueConst() const { return val_; }

    JSValue dup() const { return JS_DupValue(ctx_, val_); }

    JSValue release()
    {
        auto const val = val_;
        val_ = JS_UNINITIALIZED;
        return val;
    }

    JSValue* ptr() { return &val_; }

private:
    ValueRef(ValueRef const&) = delete;
    void operator=(ValueRef const&) = delete;

    JSContext* ctx_;
    JSValue val_;
};

class UniqueCString8
{
public:
    UniqueCString8(JSContext* ctx, char const* ptr)
        : ctx_(ctx)
        , ptr_(ptr)
    {
    }

    ~UniqueCString8() { JS_FreeCString(ctx_, ptr_); }

    char const* get() const { return ptr_; }

private:
    UniqueCString8(UniqueCString8 const&) = delete;
    UniqueCString8(UniqueCString8&&) = delete;
    void operator=(UniqueCString8 const&) = delete;
    void operator=(UniqueCString8&&) = delete;

    JSContext* ctx_;
    char const* ptr_;
};

// The name of the atom (throwing JsException, with the JS exception pending, when the conversion
// fails, e.g. at the memory limit):
OUString atomName(JSContext * ctx, JSAtom atom) {
    UniqueCString8 const name(ctx, JS_AtomToCString(ctx, atom));
    if (name.get() == nullptr) {
        throw JsException();
    }
    return OUString::fromUtf8(name.get());
}

class UniqueCString16
{
public:
    UniqueCString16(JSContext* ctx, std::uint16_t const* ptr)
        : ctx_(ctx)
        , ptr_(ptr)
    {
    }

    ~UniqueCString16() { JS_FreeCStringUTF16(ctx_, ptr_); }

    char16_t const* get() const { return reinterpret_cast<char16_t const*>(ptr_); }

private:
    UniqueCString16(UniqueCString16 const&) = delete;
    UniqueCString16(UniqueCString16&&) = delete;
    void operator=(UniqueCString16 const&) = delete;
    void operator=(UniqueCString16&&) = delete;

    JSContext* ctx_;
    std::uint16_t const* ptr_;
};

struct EnumeratorData
{
    cpo::uno::Type type;
    sal_Int32 value;
    OUString name;
};

ValueRef createDefaultValue(JSContext* ctx, cpo::uno::Type const& type);
cpo::uno::Any fromJs(JSContext* ctx, cpo::uno::Type const& type, JSValueConst val);
JSValue invokeUno(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int magic,
                  JSValueConst* func_data);
ValueRef mapTypeToJs(JSContext* ctx, cpo::uno::Type const& type);
ValueRef toJs(JSContext* ctx, cpo::uno::Any const& value);

#if defined DBG_UTIL
class Counter
{
public:
    ~Counter() { assert(count_ == 0); }

    void inc()
    {
        assert(count_ != std::numeric_limits<std::uintptr_t>::max());
        ++count_;
    }

    void dec()
    {
        assert(count_ != 0);
        --count_;
    }

private:
    std::uintptr_t count_ = 0;
};
#endif

struct RuntimeData
{
    RuntimeData(
        JSRuntime* rt,
        std::string_view source_, int line_,
        std::function<void(std::string_view level, std::string_view message)> consoleHook_,
        std::function<bool(std::string_view payload)> proxyCallHook_)
        : source(source_)
        , line(line_)
        , consoleHook(std::move(consoleHook_))
        , proxyCallHook(std::move(proxyCallHook_))
        , symbolIteratorAtom(rt)
    {
    }

    void clear() { symbolIteratorAtom = JS_ATOM_NULL; }

    JSClassID pointerClassId = 0;
    JSClassID wrapperClassId = 0;
    JSClassID enumeratorClassId = 0;
    JSClassID compoundClassId = 0;
    JSClassID typeClassId = 0;
    JSClassID enumClassId = 0;
    JSClassID structClassId = 0;
    JSClassID exceptionClassId = 0;
    JSClassID interfaceClassId = 0;
    JSClassID ctorClassId = 0;
    JSClassID singletonClassId = 0;
    JSClassID moduleClassId = 0;

    std::string source;
    int line;

    std::function<void(std::string_view level, std::string_view message)> consoleHook;

    // Hook captured by every ProxyInvocation created during this execute() call:
    std::function<bool(std::string_view payload)> proxyCallHook;

    // Set whenever the script touches the legacy UNO API outside a suppression scope:
    bool usedLegacyUnoApi = false;
    // Scopes opened by $internal.suppressLegacyUnoApiStart and not closed again; owning them here
    // ends whatever the script leaves unbalanced together with the runtime:
    std::vector<comphelper::LegacyApiWarningSuppression> legacyApiWarningSuppressions;

    std::vector<jsuno::Registration> registrations;

    AtomRef symbolIteratorAtom;

#if defined DBG_UTIL
    Counter toFinalize;
#endif
};

RuntimeData* getRuntimeData(JSRuntime* rt)
{
    return static_cast<RuntimeData*>(JS_GetRuntimeOpaque(rt));
}

RuntimeData* getRuntimeData(JSContext* ctx) { return getRuntimeData(JS_GetRuntime(ctx)); }

void addCurrentStack(JSContext * ctx, JSValueConst val) {
    JS_ThrowTypeError(ctx, "");
    ValueRef const tmp(ctx, JS_GetException(ctx));
    JSAtom const stack = JS_NewAtom(ctx, "stack");
    JS_SetProperty(ctx, val, stack, JS_GetProperty(ctx, tmp, stack));
    JS_FreeAtom(ctx, stack);
}

template <typename F> JSValue callFromJs(JSContext* ctx, F&& f)
{
    try
    {
        return f();
    }
    catch (JsException)
    {
        return JS_EXCEPTION;
    }
    catch (cpo::uno::Exception)
    {
        auto const e = cppu::getCaughtException();
        ValueRef val = toJs(ctx, e);
        addCurrentStack(ctx, val);
        return JS_Throw(ctx, val.release());
    }
    catch (std::exception& e)
    {
        return JS_ThrowPlainError(ctx, "std exception: %s", e.what());
    }
}

// Return the JS value converted to a string, in UTF-8 and with each lone surrogate replaced by
// U+FFFD, or an empty optional if converting the JS value to a string throws:
std::optional<OString> toWellFormedUtf8(JSContext * ctx, JSValueConst value) {
    std::size_t n;
    UniqueCString16 const s(ctx, JS_ToCStringLenUTF16(ctx, &n, value));
    if (s.get() == nullptr) {
        return {};
    }
    OUStringBuffer buf;
    for (std::size_t i = 0; i != n; ++i) {
        auto const c = s.get()[i];
        if (rtl::isHighSurrogate(c) && i + 1 != n && rtl::isLowSurrogate(s.get()[i + 1])) {
            buf.append(c);
            buf.append(s.get()[++i]);
        } else if (rtl::isSurrogate(c)) {
            buf.append(u'\xFFFD');
        } else {
            buf.append(c);
        }
    }
    return buf.makeStringAndClear().toUtf8();
}

OString joinConsoleArgs(JSContext * ctx, int argc, JSValueConst * argv) {
    OStringBuffer buf;
    for (int i = 0; i != argc; ++i) {
        auto const s = toWellFormedUtf8(ctx, argv[i]);
        if (!s) {
            throw JsException();
        }
        if (i != 0) {
            buf.append(' ');
        }
        buf.append(*s);
    }
    return buf.makeStringAndClear();
}

OString appendConsoleStack(JSContext * ctx, OString const & text) {
    JS_ThrowTypeError(ctx, "");
    ValueRef const tmp(ctx, JS_GetException(ctx));
    ValueRef const stack(ctx, JS_GetPropertyStr(ctx, tmp, "stack"));
    auto const s = toWellFormedUtf8(ctx, stack);
    if (!s) {
        return text;
    }
    // Drop the topmost synthetic "at error (native)" frame for the TypeError we invoked:
    std::string_view bottom(*s);
    if (auto const i = bottom.find('\n');
        i != std::string_view::npos
        && bottom.substr(0, i).find("(native)") != std::string_view::npos)
    {
        bottom = bottom.substr(i + 1);
    }
    if (bottom.empty()) {
        return text;
    }
    return text + (text.isEmpty() ? "" : "\n") + bottom;
}

JSValue consoleAssert(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    return callFromJs(ctx, [ctx, argc, argv] {
        if (argc == 0) {
            return JS_UNDEFINED;
        }
        auto const ok = JS_ToBool(ctx, argv[0]);
        if (ok == -1) {
            throw JsException();
        }
        if (ok != 0) {
            return JS_UNDEFINED;
        }
        getRuntimeData(ctx)->consoleHook(
            "assert", appendConsoleStack(ctx, joinConsoleArgs(ctx, argc - 1, argv + 1)));
        return JS_UNDEFINED;
    });
}

JSValue consoleDebug(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    return callFromJs(ctx, [ctx, argc, argv] {
        getRuntimeData(ctx)->consoleHook("debug", joinConsoleArgs(ctx, argc, argv));
        return JS_UNDEFINED;
    });
}

JSValue consoleError(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    return callFromJs(ctx, [ctx, argc, argv] {
        getRuntimeData(ctx)->consoleHook(
            "error", appendConsoleStack(ctx, joinConsoleArgs(ctx, argc, argv)));
        return JS_UNDEFINED;
    });
}

JSValue consoleInfo(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    return callFromJs(ctx, [ctx, argc, argv] {
        getRuntimeData(ctx)->consoleHook("info", joinConsoleArgs(ctx, argc, argv));
        return JS_UNDEFINED;
    });
}

JSValue consoleLog(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    return callFromJs(ctx, [ctx, argc, argv] {
        getRuntimeData(ctx)->consoleHook("log", joinConsoleArgs(ctx, argc, argv));
        return JS_UNDEFINED;
    });
}

JSValue consoleTrace(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    return callFromJs(ctx, [ctx, argc, argv] {
        getRuntimeData(ctx)->consoleHook(
            "trace", appendConsoleStack(ctx, joinConsoleArgs(ctx, argc, argv)));
        return JS_UNDEFINED;
    });
}

JSValue consoleWarn(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    return callFromJs(ctx, [ctx, argc, argv] {
        getRuntimeData(ctx)->consoleHook(
            "warn", appendConsoleStack(ctx, joinConsoleArgs(ctx, argc, argv)));
        return JS_UNDEFINED;
    });
}

rtl_uString* stringAcquire(OUString const& id)
{
    rtl_uString_acquire(id.pData);
    return id.pData;
}

void pointerFinalizer(JSRuntime* rt, JSValueConst val)
{
#if defined DBG_UTIL
    getRuntimeData(rt)->toFinalize.dec();
#endif
    delete static_cast<css::script::InvocationInfo const*>(
        JS_GetOpaque(val, getRuntimeData(rt)->pointerClassId));
}

JSValue enumerationIteratorNext(JSContext* ctx, JSValueConst, int, JSValueConst*, int,
                                JSValueConst* func_data)
{
    return callFromJs(ctx, [ctx, func_data] {
        cpo::uno::Reference<css::container::XEnumeration> en(
            static_cast<cpo::uno::XInterface*>(
                JS_GetOpaque(func_data[0], getRuntimeData(ctx)->wrapperClassId)),
            cpo::uno::UNO_QUERY_THROW);
        ValueRef val(ctx, JS_NewObject(ctx));
        if (en->hasMoreElements())
        {
            JS_SetPropertyStr(ctx, val, "value", toJs(ctx, en->nextElement()).release());
            JS_SetPropertyStr(ctx, val, "done", JS_FALSE);
        }
        else
        {
            JS_SetPropertyStr(ctx, val, "value", JS_UNDEFINED);
            JS_SetPropertyStr(ctx, val, "done", JS_TRUE);
        }
        return val.release();
    });
}

JSValue enumerationIterator(JSContext* ctx, JSValueConst this_val, int, JSValueConst*)
{
    return callFromJs(ctx, [ctx, this_val] {
        ValueRef iter(ctx, JS_NewObject(ctx));
        JS_SetPropertyStr(ctx, iter, "next",
                          JS_NewCFunctionData(ctx, enumerationIteratorNext, 0, 0, 1,
                                              const_cast<JSValueConst*>(&this_val)));
        return iter.release();
    });
}

void collectOverloadMembers(
    OUString const & ann, typelib_InterfaceTypeDescription * ifaceTd, std::set<OUString> & visited,
    std::vector<OUString> & members)
{
    auto const interfaceName = OUString::unacquired(&ifaceTd->aBase.pTypeName);
    if (!visited.insert(interfaceName).second) {
        return;
    }
    for (sal_Int32 i = 0; i != ifaceTd->nBaseTypes; ++i) {
        collectOverloadMembers(ann, ifaceTd->ppBaseTypes[i], visited, members);
    }
    for (sal_Int32 i = 0; i != ifaceTd->nMembers; ++i) {
        typelib_TypeDescription * memberTd = nullptr;
        typelib_typedescriptionreference_getDescription(&memberTd, ifaceTd->ppMembers[i]);
        if (memberTd == nullptr) {
            throw cpo::uno::RuntimeException(
                OUString::Concat("findOverloads: no description for member of ") + interfaceName);
        }
        if (memberTd->eTypeClass == typelib_TypeClass_INTERFACE_METHOD) {
            for (sal_Int32 j = 0; j != memberTd->nAnnotations; ++j) {
                if (OUString::unacquired(&memberTd->ppAnnotations[j]) == ann) {
                    members.push_back(
                        OUString::unacquired(
                            &reinterpret_cast<typelib_InterfaceMethodTypeDescription *>(memberTd)
                                ->aBase.pMemberName));
                    break;
                }
            }
        }
        typelib_typedescription_release(memberTd);
    }
}

std::vector<OUString> findOverloads(
   cpo::uno::Reference<cpo::uno::XInterface> const & object, std::u16string_view name)
{
    cpo::uno::Reference<css::lang::XTypeProvider> const tp(object, cpo::uno::UNO_QUERY);
    if (!tp.is()) {
        return {};
    }
    std::set<OUString> visited;
    std::vector<OUString> members;
    for (auto const & type: tp->getTypes()) {
        cpo::uno::TypeDescription desc(type);
        if (!desc.is() || desc.get()->eTypeClass != typelib_TypeClass_INTERFACE) {
            throw cpo::uno::RuntimeException(
                u"findOverloads: XTypeProvider returned a non-interface type"_ustr);
        }
        desc.makeComplete();
        collectOverloadMembers(
            OUString(OUString::Concat("overload=") + name),
            reinterpret_cast<typelib_InterfaceTypeDescription *>(desc.get()), visited, members);
    }
    return members;
}

bool isUnoAnyInstance(JSContext * ctx, JSValueConst val) {
    ValueRef const global(ctx, JS_GetGlobalObject(ctx));
    if (JS_IsException(global)) {
        throw JsException();
    }
    ValueRef const uno(ctx, JS_GetPropertyStr(ctx, global, "uno"));
    if (JS_IsException(uno)) {
        throw JsException();
    }
    ValueRef const anyCtor(ctx, JS_GetPropertyStr(ctx, uno, "Any"));
    if (JS_IsException(anyCtor)) {
        throw JsException();
    }
    auto const r = JS_IsInstanceOf(ctx, val, anyCtor);
    if (r == -1) {
        throw JsException();
    }
    return r == 1;
}

std::optional<cpo::uno::Type> getOptionalType(cpo::uno::Type const & type) {
    if (type.getTypeClass() != cpo::uno::TypeClass_STRUCT
        || !type.getTypeName().startsWith(u"com.sun.star.beans.Optional<"))
    {
        return std::nullopt;
    }
    cpo::uno::TypeDescription desc(type);
    desc.makeComplete();
    auto const compDesc = reinterpret_cast<typelib_CompoundTypeDescription const *>(desc.get());
    assert(compDesc->nMembers == 2);
    return cpo::uno::Type(compDesc->ppTypeRefs[1]);
}

bool hasIsPresentProperty(JSContext * ctx, JSValueConst val) {
    if (JS_IsNull(val) || !JS_IsObject(val)) {
        return false;
    }
    AtomRef const atom(ctx, JS_NewAtomLen(ctx, "IsPresent", 9));
    if (atom == JS_ATOM_NULL) {
        return false;
    }
    return JS_HasProperty(ctx, val, atom) == 1;
}

bool isCompoundOfType(JSContext * ctx, JSValueConst val, cpo::uno::Type const & type) {
    if (JS_GetClassID(val) != getRuntimeData(ctx)->compoundClassId) {
        return false;
    }
    cpo::uno::Type const valType(static_cast<typelib_TypeDescriptionReference *>(
        JS_GetOpaque(val, getRuntimeData(ctx)->compoundClassId)));
    cpo::uno::TypeDescription desc(valType);
    desc.makeComplete();
    auto const targetName = type.getTypeName();
    for (auto p = reinterpret_cast<typelib_CompoundTypeDescription const *>(desc.get());
         p != nullptr; p = p->pBaseTypeDescription)
    {
        if (cpo::uno::Type(p->aBase.pWeakRef).getTypeName() == targetName) {
            return true;
        }
    }
    return false;
}

enum class ArgumentFit { None, Loose, Exact };

ArgumentFit argumentFit(
    JSContext * ctx, cpo::reflection::ParamMode mode, cpo::uno::Type const & type, JSValueConst val)
{
    // An out or inout parameter takes a holder object, which is orthogonal to type; treat every
    // candidate as loose so the tie-break falls to any in parameters alongside it:
    if (mode != cpo::reflection::ParamMode_IN) {
        return ArgumentFit::Loose;
    }
    switch (type.getTypeClass()) {
    case cpo::uno::TypeClass_BOOLEAN:
        return JS_IsBool(val) ? ArgumentFit::Exact : ArgumentFit::None;
    case cpo::uno::TypeClass_BYTE:
    case cpo::uno::TypeClass_SHORT:
    case cpo::uno::TypeClass_UNSIGNED_SHORT:
    case cpo::uno::TypeClass_LONG:
    case cpo::uno::TypeClass_UNSIGNED_LONG:
    case cpo::uno::TypeClass_FLOAT:
    case cpo::uno::TypeClass_DOUBLE:
        return JS_IsNumber(val) ? ArgumentFit::Exact : ArgumentFit::None;
    case cpo::uno::TypeClass_HYPER:
    case cpo::uno::TypeClass_UNSIGNED_HYPER:
        return JS_IsBigInt(val) ? ArgumentFit::Exact : ArgumentFit::None;
    case cpo::uno::TypeClass_CHAR:
    case cpo::uno::TypeClass_STRING:
        return JS_IsString(val) ? ArgumentFit::Exact : ArgumentFit::None;
    case cpo::uno::TypeClass_TYPE:
        return JS_GetClassID(val) == getRuntimeData(ctx)->typeClassId
            ? ArgumentFit::Exact : ArgumentFit::None;
    case cpo::uno::TypeClass_ANY:
        return isUnoAnyInstance(ctx, val) ? ArgumentFit::Exact : ArgumentFit::Loose;
    case cpo::uno::TypeClass_SEQUENCE:
        return JS_IsArray(val) || JS_GetTypedArrayType(val) != -1
            ? ArgumentFit::Exact : ArgumentFit::None;
    case cpo::uno::TypeClass_ENUM:
        if (JS_GetClassID(val) == getRuntimeData(ctx)->enumeratorClassId) {
            auto const data = static_cast<EnumeratorData const *>(
                JS_GetOpaque(val, getRuntimeData(ctx)->enumeratorClassId));
            assert(data != nullptr);
            if (data->type == type) {
                return ArgumentFit::Exact;
            }
        }
        return ArgumentFit::None;
    case cpo::uno::TypeClass_STRUCT:
    case cpo::uno::TypeClass_EXCEPTION:
        if (auto const type2 = getOptionalType(type)) {
            if (JS_IsNull(val) || JS_IsUndefined(val)) {
                return ArgumentFit::Exact;
            }
            if (!isCompoundOfType(ctx, val, type)) {
                if (hasIsPresentProperty(ctx, val)) {
                    return ArgumentFit::Loose;
                }
                return argumentFit(ctx, mode, *type2, val);
            }
        }
        if (JS_GetClassID(val) == getRuntimeData(ctx)->compoundClassId) {
            return ArgumentFit::Exact;
        }
        if (JS_IsObject(val) && !JS_IsArray(val) && JS_GetTypedArrayType(val) == -1
            && !isUnoAnyInstance(ctx, val)
            && JS_GetClassID(val) != getRuntimeData(ctx)->wrapperClassId
            && JS_GetClassID(val) != getRuntimeData(ctx)->enumeratorClassId
            && JS_GetClassID(val) != getRuntimeData(ctx)->typeClassId)
        {
            // Conservatively:
            return ArgumentFit::Loose;
        }
        return ArgumentFit::None;
    case cpo::uno::TypeClass_INTERFACE:
    {
        if (JS_IsNull(val)) {
            return ArgumentFit::Exact;
        }
        if (JS_GetClassID(val) != getRuntimeData(ctx)->wrapperClassId) {
            return ArgumentFit::None;
        }
        auto const iface = static_cast<cpo::uno::XInterface *>(
            JS_GetOpaque(val, getRuntimeData(ctx)->wrapperClassId));
        return iface != nullptr
                && cpo::uno::Reference(iface)->queryInterface(type).hasValue()
            ? ArgumentFit::Exact : ArgumentFit::None;
    }
    default:
        O3TL_UNREACHABLE;
    }
}

int scoreOverload(
    JSContext * ctx, css::script::InvocationInfo const & info, int argc, JSValueConst * argv)
{
    int exact = 0;
    for (int i = 0; i != argc; ++i) {
        switch (argumentFit(ctx, info.aParamModes[i], info.aParamTypes[i], argv[i])) {
        case ArgumentFit::None:
            return -1;
        case ArgumentFit::Loose:
            break;
        case ArgumentFit::Exact:
            ++exact;
            break;
        }
    }
    return exact;
}

JSValue overloadDispatch(
    JSContext * ctx, JSValueConst this_val, int argc, JSValueConst * argv, int, JSValueConst * data)
{
    return callFromJs(ctx, [&]() -> JSValue {
        auto const obj = static_cast<cpo::uno::XInterface *>(
            JS_GetOpaque(this_val, getRuntimeData(ctx)->wrapperClassId));
        if (obj == nullptr) {
            JS_ThrowTypeError(ctx, "overload dispatch: missing this");
            throw JsException();
        }
        cpo::uno::Reference<css::script::XInvocation2> invoke(
            css::script::Invocation::create(comphelper::getProcessComponentContext())
                ->createInstanceWithArguments({cpo::uno::Any(cpo::uno::Reference(obj))}),
            cpo::uno::UNO_QUERY_THROW);
        // data[0] is a JS array of the overload set's method names:
        ValueRef const lenVal(ctx, JS_GetPropertyStr(ctx, data[0], "length"));
        std::uint32_t nMembers = 0;
        JS_ToUint32(ctx, &nMembers, lenVal);
        std::vector<css::script::InvocationInfo> matches;
        for (std::uint32_t i = 0; i != nMembers; ++i) {
            ValueRef const nameVal(ctx, JS_GetPropertyUint32(ctx, data[0], i));
            UniqueCString8 const nameStr(ctx, JS_ToCString(ctx, nameVal));
            if (nameStr.get() == nullptr) {
                throw cpo::uno::RuntimeException(
                    u"overload dispatch: JS_ToCString failed on the member-name array"_ustr);
            }
            // A css::script::Invocation limitation, not specific to overloading, is that it cannot
            // properly handle cases where an object implements unrelated interfaces X1 and X2 that
            // each have a method f that adds to the same overload set (just the same as when X1::f
            // and X2::f are not in overload sets, and css::script::Invocation can't decide which
            // implementation of f to invoke):
            auto info = invoke->getInfoForName(OUString::fromUtf8(nameStr.get()), false);
            if (info.aParamTypes.getLength() == argc) {
                matches.push_back(info);
            }
        }
        if (matches.empty()) {
            JS_ThrowTypeError(ctx, "overload dispatch: no member matches %d argument(s)", argc);
            throw JsException();
        }
        std::optional<css::script::InvocationInfo> chosen;
        if (matches.size() == 1) {
            chosen = matches.front();
        } else {
            auto bestScore = -1;
            auto tied = false;
            for (auto const & info: matches) {
                auto const score = scoreOverload(ctx, info, argc, argv);
                if (score == -1) {
                    continue;
                }
                if (score > bestScore) {
                    bestScore = score;
                    chosen = info;
                    tied = false;
                } else if (score == bestScore) {
                    tied = true;
                }
            }
            if (!chosen) {
                OStringBuffer buf;
                for (auto const & info: matches) {
                    buf.append(" " + info.aName.toUtf8());
                }
                JS_ThrowTypeError(
                    ctx, "overload dispatch: no member matches the argument types (candidates:%s)",
                    buf.makeStringAndClear().getStr());
                throw JsException();
            }
            if (tied) {
                JS_ThrowTypeError(
                    ctx,
                    "overload dispatch: ambiguous call, %s and at least one other candidate match"
                        " equally well",
                    chosen->aName.toUtf8().getStr());
                throw JsException();
            }
        }
        ValueRef data0(ctx, JS_NewObjectClass(ctx, getRuntimeData(ctx)->pointerClassId));
        [[maybe_unused]] auto const e
            = JS_SetOpaque(data0, new css::script::InvocationInfo(*chosen));
        assert(e == 0);
#if defined DBG_UTIL
        getRuntimeData(ctx)->toFinalize.inc();
#endif
        ValueRef fn(
            ctx,
            JS_NewCFunctionData(
                ctx, invokeUno, chosen->aParamTypes.getLength(), 0, 1, data0.ptr()));
        return JS_Call(ctx, fn, this_val, argc, argv);
    });
}

int wrapperGetOwnProperty(JSContext* ctx, JSPropertyDescriptor* desc, JSValueConst obj, JSAtom atom)
{
    try
    {
        if (atom == getRuntimeData(ctx)->symbolIteratorAtom)
        {
            cpo::uno::Reference<css::container::XEnumeration> en(
                static_cast<cpo::uno::XInterface*>(
                    JS_GetOpaque(obj, getRuntimeData(ctx)->wrapperClassId)),
                cpo::uno::UNO_QUERY);
            if (!en.is())
            {
                return 0;
            }
            if (desc != nullptr)
            {
                desc->flags = JS_PROP_C_W_E;
                desc->value = JS_NewCFunction(ctx, enumerationIterator, "[Symbol.iterator]", 0);
                desc->getter = JS_UNDEFINED;
                desc->setter = JS_UNDEFINED;
            }
            return 1;
        }
        ValueRef const v(ctx, JS_AtomToString(ctx, atom));
        if (!JS_IsString(v))
        {
            return 0;
        }
        auto const name = atomName(ctx, atom);
        // Check for UNO interface method overloads:
        cpo::uno::Reference<cpo::uno::XInterface> const object(
            static_cast<cpo::uno::XInterface *>(
                JS_GetOpaque(obj, getRuntimeData(ctx)->wrapperClassId)));
        auto const overloads = findOverloads(object, name);
        if (!overloads.empty()) {
            if (desc != nullptr) {
                ValueRef membersArr(ctx, JS_NewArray(ctx));
                for (std::size_t i = 0; i != overloads.size(); ++i) {
                    JS_SetPropertyUint32(
                        ctx, membersArr, i, JS_NewString(ctx, overloads[i].toUtf8().getStr()));
                }
                desc->flags = JS_PROP_C_W_E;
                desc->value = JS_NewCFunctionData(ctx, overloadDispatch, 0, 0, 1, membersArr.ptr());
                desc->getter = JS_UNDEFINED;
                desc->setter = JS_UNDEFINED;
            }
            return 1;
        }
        cpo::uno::Reference<css::script::XInvocation2> invoke(
            css::script::Invocation::create(comphelper::getProcessComponentContext())
                ->createInstanceWithArguments(
                    { cpo::uno::Any(object) }),
            cpo::uno::UNO_QUERY_THROW);
        css::script::InvocationInfo info;
        try
        {
            info = invoke->getInfoForName(name, false);
        }
        catch (css::lang::IllegalArgumentException)
        {
            return 0;
        }
        if (desc != nullptr)
        {
            switch (info.eMemberType)
            {
                case css::script::MemberType_METHOD:
                {
                    ValueRef data(ctx, JS_NewObjectClass(ctx, getRuntimeData(ctx)->pointerClassId));
                    [[maybe_unused]] auto const e
                        = JS_SetOpaque(data, new css::script::InvocationInfo(info));
                    assert(e == 0); //TODO
#if defined DBG_UTIL
                    getRuntimeData(ctx)->toFinalize.inc();
#endif
                    desc->flags = JS_PROP_C_W_E;
                    desc->value = JS_NewCFunctionData(ctx, invokeUno, info.aParamTypes.getLength(),
                                                      0, 1, data.ptr());
                    desc->getter = JS_UNDEFINED;
                    desc->setter = JS_UNDEFINED;
                    break;
                }
                case css::script::MemberType_PROPERTY:
                    desc->flags = JS_PROP_C_W_E;
                    desc->value = toJs(ctx, invoke->getValue(info.aName)).release();
                    desc->getter = JS_UNDEFINED;
                    desc->setter = JS_UNDEFINED;
                    break;
                default:
                    O3TL_UNREACHABLE;
            }
        }
        return 1;
    }
    catch (JsException)
    {
        return -1;
    }
    catch (cpo::uno::Exception&)
    {
        auto const e = cppu::getCaughtException();
        ValueRef val = toJs(ctx, e);
        addCurrentStack(ctx, val);
        JS_Throw(ctx, val.release());
        return -1;
    }
    catch (std::exception& e)
    {
        JS_ThrowPlainError(ctx, "std exception: %s", e.what());
        return -1;
    }
}

int wrapperSetProperty(JSContext* ctx, JSValueConst obj, JSAtom atom, JSValueConst value,
                       JSValueConst, int flags)
{
    try
    {
        ValueRef const v(ctx, JS_AtomToString(ctx, atom));
        if (JS_IsString(v))
        {
            cpo::uno::Reference<css::script::XInvocation2> invoke(
                css::script::Invocation::create(comphelper::getProcessComponentContext())
                    ->createInstanceWithArguments(
                        { cpo::uno::Any(cpo::uno::Reference(static_cast<cpo::uno::XInterface*>(
                            JS_GetOpaque(obj, getRuntimeData(ctx)->wrapperClassId)))) }),
                cpo::uno::UNO_QUERY_THROW);
            css::script::InvocationInfo info;
            auto prop = false;
            try
            {
                info = invoke->getInfoForName(atomName(ctx, atom),
                                              false);
                prop = info.eMemberType == css::script::MemberType_PROPERTY;
            }
            catch (css::lang::IllegalArgumentException)
            {
            }
            if (prop)
            {
                invoke->setValue(info.aName, fromJs(ctx, info.aType, value));
                return 1;
            }
        }
        return JS_DefinePropertyValue(ctx, obj, atom, JS_DupValue(ctx, value),
                                      JS_PROP_C_W_E | (flags & JS_PROP_THROW));
    }
    catch (JsException)
    {
        return -1;
    }
    catch (cpo::uno::Exception)
    {
        auto const e = cppu::getCaughtException();
        ValueRef val(ctx, toJs(ctx, e).release());
        addCurrentStack(ctx, val);
        JS_Throw(ctx, val.release());
        return -1;
    }
    catch (std::exception& e)
    {
        JS_ThrowPlainError(ctx, "std exception: %s", e.what());
        return -1;
    }
}

void wrapperFinalizer(JSRuntime* rt, JSValueConst val)
{
#if defined DBG_UTIL
    getRuntimeData(rt)->toFinalize.dec();
#endif
    static_cast<cpo::uno::XInterface*>(JS_GetOpaque(val, getRuntimeData(rt)->wrapperClassId))
        ->release();
}

JSValue wrapperToString(JSContext* ctx, JSValueConst this_val, int, JSValueConst*)
{
    return callFromJs(ctx, [ctx, this_val] {
        std::ostringstream s;
        s << cpo::uno::Reference(static_cast<cpo::uno::XInterface*>(
            JS_GetOpaque(this_val, getRuntimeData(ctx)->wrapperClassId)));
        return JS_NewString(ctx, s.str().c_str());
    });
}

JSValue wrapUnoObject(JSContext* ctx, cpo::uno::Reference<cpo::uno::XInterface> const& obj)
{
    if (!obj.is())
    {
        return JS_NULL;
    }
    auto const val = JS_NewObjectClass(ctx, getRuntimeData(ctx)->wrapperClassId);
    [[maybe_unused]] auto const e = JS_SetOpaque(val, obj.get());
    assert(e == 0); //TODO
    obj->acquire();
#if defined DBG_UTIL
    getRuntimeData(ctx)->toFinalize.inc();
#endif
    return val;
}

void enumeratorFinalizer(JSRuntime* rt, JSValueConst val)
{
#if defined DBG_UTIL
    getRuntimeData(rt)->toFinalize.dec();
#endif
    delete static_cast<EnumeratorData const*>(
        JS_GetOpaque(val, getRuntimeData(rt)->enumeratorClassId));
}

JSValue enumeratorToString(JSContext* ctx, JSValueConst this_val, int, JSValueConst*)
{
    return callFromJs(ctx, [ctx, this_val] {
        auto const data = static_cast<EnumeratorData const*>(
            JS_GetOpaque(this_val, getRuntimeData(ctx)->enumeratorClassId));
        return JS_NewStringUTF16(ctx, reinterpret_cast<std::uint16_t const*>(data->name.getStr()),
                                 data->name.getLength());
    });
}

OString compoundMemberName(typelib_CompoundTypeDescription const * compound, sal_Int32 i) {
    if (i == 0 && OUString::unacquired(&compound->aBase.pTypeName) == u"cpo.uno.Exception") {
        return "message"_ostr; // instead of UNOIDL's "Message"
    }
    return OUString::unacquired(&compound->ppMemberNames[i]).toUtf8();
}

JSValue exceptionToString(JSContext * ctx, JSValueConst this_val, int, JSValueConst *) {
    return callFromJs(ctx, [ctx, this_val] {
        auto const type = static_cast<typelib_TypeDescriptionReference *>(
            JS_GetOpaque2(ctx, this_val, getRuntimeData(ctx)->compoundClassId));
        if (type == nullptr) {
            throw JsException();
        }
        ValueRef const message(ctx, JS_GetPropertyStr(ctx, this_val, "message"));
        if (JS_IsException(message)) {
            throw JsException();
        }
        std::size_t n;
        UniqueCString16 const p(ctx, JS_ToCStringLenUTF16(ctx, &n, message));
        if (p.get() == nullptr) {
            throw JsException();
        }
        OUString const s(
            OUString::unacquired(&type->pTypeName) + ": " + std::u16string_view(p.get(), n));
        return JS_NewStringUTF16(
            ctx, reinterpret_cast<std::uint16_t const *>(s.getStr()), s.getLength());
    });
}

void compoundFinalizer(JSRuntime* rt, JSValueConst val)
{
#if defined DBG_UTIL
    getRuntimeData(rt)->toFinalize.dec();
#endif
    typelib_typedescriptionreference_release(static_cast<typelib_TypeDescriptionReference*>(
        JS_GetOpaque(val, getRuntimeData(rt)->compoundClassId)));
}

typelib_TypeDescriptionReference* typeAcquire(cpo::uno::Type const& type)
{
    auto const ref = type.getTypeLibType();
    typelib_typedescriptionreference_acquire(ref);
    return ref;
}

void typeFinalizer(JSRuntime* rt, JSValueConst val)
{
#if defined DBG_UTIL
    getRuntimeData(rt)->toFinalize.dec();
#endif
    typelib_typedescriptionreference_release(static_cast<typelib_TypeDescriptionReference*>(
        JS_GetOpaque(val, getRuntimeData(rt)->typeClassId)));
}

JSValue typeToString(JSContext* ctx, JSValueConst this_val, int, JSValueConst*)
{
    return callFromJs(ctx, [ctx, this_val] {
        auto const name
            = cpo::uno::Type(static_cast<typelib_TypeDescriptionReference*>(
                                 JS_GetOpaque(this_val, getRuntimeData(ctx)->typeClassId)))
                  .getTypeName();
        return JS_NewStringUTF16(ctx, reinterpret_cast<std::uint16_t const*>(name.getStr()),
                                 name.getLength());
    });
}

void setTypeProperty(JSContext* ctx, JSValueConst obj, char const* prop, cpo::uno::Type const& type)
{
    ValueRef val(ctx, JS_NewObjectClass(ctx, getRuntimeData(ctx)->typeClassId));
    [[maybe_unused]] auto const e = JS_SetOpaque(val, typeAcquire(type));
    assert(e == 0); //TODO
#if defined DBG_UTIL
    getRuntimeData(ctx)->toFinalize.inc();
#endif
    JS_SetPropertyStr(ctx, obj, prop, val.release());
}

JSValue unoTypeSequence(JSContext* ctx, JSValueConst, [[maybe_unused]] int argc, JSValueConst* argv)
{
    assert(argc >= 1);
    return callFromJs(ctx, [ctx, argv] {
        if (JS_GetClassID(argv[0]) != getRuntimeData(ctx)->typeClassId)
        {
            JS_ThrowTypeError(ctx, "TODO: BAD UNO TYPE VALUE");
            throw JsException();
        }
        cpo::uno::Type const type(
            cpo::uno::TypeClass_SEQUENCE,
            "[]"
                + cpo::uno::Type(static_cast<typelib_TypeDescriptionReference*>(
                                     JS_GetOpaque(argv[0], getRuntimeData(ctx)->typeClassId)))
                      .getTypeName());
        ValueRef val(ctx, JS_NewObjectClass(ctx, getRuntimeData(ctx)->typeClassId));
        [[maybe_unused]] auto const e = JS_SetOpaque(val, typeAcquire(type));
        assert(e == 0); //TODO
#if defined DBG_UTIL
        getRuntimeData(ctx)->toFinalize.inc();
#endif
        return val.release();
    });
}

JSValue unoTypeEnum(JSContext* ctx, JSValueConst, [[maybe_unused]] int argc, JSValueConst* argv)
{
    assert(argc >= 1);
    return callFromJs(ctx, [ctx, argv] {
        if (JS_GetClassID(argv[0]) != getRuntimeData(ctx)->enumClassId)
        {
            JS_ThrowTypeError(ctx, "TODO: BAD UNO TYPE VALUE");
            throw JsException();
        }
        cpo::uno::Type const type(static_cast<typelib_TypeDescriptionReference*>(
            JS_GetOpaque(argv[0], getRuntimeData(ctx)->enumClassId)));
        ValueRef val(ctx, JS_NewObjectClass(ctx, getRuntimeData(ctx)->typeClassId));
        [[maybe_unused]] auto const e = JS_SetOpaque(val, typeAcquire(type));
        assert(e == 0); //TODO
#if defined DBG_UTIL
        getRuntimeData(ctx)->toFinalize.inc();
#endif
        return val.release();
    });
}

JSValue unoTypeStruct(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
    return callFromJs(ctx, [ctx, argc, argv] {
        assert(argc >= 1);
        ValueRef data(ctx, JS_GetPropertyStr(ctx, argv[0], "'data"));
        if (JS_IsException(data))
        {
            throw JsException();
        }
        if (JS_GetClassID(data) != getRuntimeData(ctx)->structClassId)
        {
            JS_ThrowTypeError(ctx, "TODO: BAD UNO TYPE VALUE");
            throw JsException();
        }
        cpo::uno::Reference td(static_cast<cpo::reflection::XStructTypeDescription*>(
            JS_GetOpaque(data, getRuntimeData(ctx)->structClassId)));
        OUStringBuffer buf(td->getName());
        auto const params = td->getTypeParameters();
        if (params.hasElements())
        {
            if (argc < 2)
            {
                JS_ThrowSyntaxError(ctx, "TODO: MISSING TYPE ARGUMENTS");
                throw JsException();
            }
            if (!JS_IsArray(argv[1]))
            {
                JS_ThrowTypeError(ctx, "TODO: BAD TYPE ARGUMENTS");
                throw JsException();
            }
            ValueRef len1(ctx, JS_GetPropertyStr(ctx, argv[1], "length"));
            if (JS_IsException(len1))
            {
                throw JsException();
            }
            std::int64_t len2;
            auto const e = JS_ToInt64(ctx, &len2, len1);
            if (e != 0)
            {
                throw JsException();
            }
            if (len2 != params.getLength())
            {
                JS_ThrowTypeError(ctx, "TODO: BAD TYPE ARGUMENTS");
                throw JsException();
            }
            buf.append('<');
            for (sal_Int32 i = 0; i != params.getLength(); ++i)
            {
                if (i != 0)
                {
                    buf.append(',');
                }
                ValueRef arg(ctx, JS_GetPropertyInt64(ctx, argv[1], i));
                if (JS_IsException(arg))
                {
                    throw JsException();
                }
                if (JS_GetClassID(arg) != getRuntimeData(ctx)->typeClassId)
                {
                    JS_ThrowTypeError(ctx, "TODO: BAD TYPE ARGUMENT");
                    throw JsException();
                }
                cpo::uno::Type argType(static_cast<typelib_TypeDescriptionReference*>(
                    JS_GetOpaque(arg, getRuntimeData(ctx)->typeClassId)));
                switch (argType.getTypeClass())
                {
                    case cpo::uno::TypeClass_VOID:
                    case cpo::uno::TypeClass_UNSIGNED_SHORT:
                    case cpo::uno::TypeClass_UNSIGNED_LONG:
                    case cpo::uno::TypeClass_UNSIGNED_HYPER:
                    case cpo::uno::TypeClass_EXCEPTION:
                        JS_ThrowTypeError(ctx, "TODO: BAD TYPE ARGUMENT");
                        throw JsException();
                    default:
                        break;
                }
                buf.append(argType.getTypeName());
            }
            buf.append('>');
        }
        cpo::uno::Type const type(td->getTypeClass(), buf.makeStringAndClear());
        ValueRef val(ctx, JS_NewObjectClass(ctx, getRuntimeData(ctx)->typeClassId));
        [[maybe_unused]] auto const e = JS_SetOpaque(val, typeAcquire(type));
        assert(e == 0); //TODO
#if defined DBG_UTIL
        getRuntimeData(ctx)->toFinalize.inc();
#endif
        return val.release();
    });
}

JSValue unoTypeException(JSContext* ctx, JSValueConst, [[maybe_unused]] int argc, JSValueConst* argv)
{
    assert(argc >= 1);
    return callFromJs(ctx, [ctx, argv] {
        ValueRef data(ctx, JS_GetPropertyStr(ctx, argv[0], "'data"));
        if (JS_IsException(data))
        {
            throw JsException();
        }
        if (JS_GetClassID(data) != getRuntimeData(ctx)->exceptionClassId)
        {
            JS_ThrowTypeError(ctx, "TODO: BAD UNO TYPE VALUE");
            throw JsException();
        }
        cpo::uno::Type const type(static_cast<typelib_TypeDescriptionReference*>(
            JS_GetOpaque(data, getRuntimeData(ctx)->exceptionClassId)));
        ValueRef val(ctx, JS_NewObjectClass(ctx, getRuntimeData(ctx)->typeClassId));
        [[maybe_unused]] auto const e = JS_SetOpaque(val, typeAcquire(type));
        assert(e == 0); //TODO
#if defined DBG_UTIL
        getRuntimeData(ctx)->toFinalize.inc();
#endif
        return val.release();
    });
}

JSValue unoTypeInterface(JSContext* ctx, JSValueConst, [[maybe_unused]] int argc, JSValueConst* argv)
{
    assert(argc >= 1);
    return callFromJs(ctx, [ctx, argv] {
        if (JS_GetClassID(argv[0]) != getRuntimeData(ctx)->interfaceClassId)
        {
            JS_ThrowTypeError(ctx, "TODO: BAD UNO TYPE VALUE");
            throw JsException();
        }
        cpo::uno::Type const type(static_cast<typelib_TypeDescriptionReference*>(
            JS_GetOpaque(argv[0], getRuntimeData(ctx)->interfaceClassId)));
        ValueRef val(ctx, JS_NewObjectClass(ctx, getRuntimeData(ctx)->typeClassId));
        [[maybe_unused]] auto const e = JS_SetOpaque(val, typeAcquire(type));
        assert(e == 0); //TODO
#if defined DBG_UTIL
        getRuntimeData(ctx)->toFinalize.inc();
#endif
        return val.release();
    });
}

void enumFinalizer(JSRuntime* rt, JSValueConst val)
{
#if defined DBG_UTIL
    getRuntimeData(rt)->toFinalize.dec();
#endif
    typelib_typedescriptionreference_release(static_cast<typelib_TypeDescriptionReference*>(
        JS_GetOpaque(val, getRuntimeData(rt)->enumClassId)));
}

void structFinalizer(JSRuntime* rt, JSValueConst val)
{
#if defined DBG_UTIL
    getRuntimeData(rt)->toFinalize.dec();
#endif
    static_cast<cpo::reflection::XStructTypeDescription*>(
        JS_GetOpaque(val, getRuntimeData(rt)->structClassId))
        ->release();
}

JSValue structCtor(JSContext* ctx, JSValueConst new_target, int argc, JSValueConst* argv)
{
    return callFromJs(ctx, [ctx, new_target, argc, argv] {
        ValueRef data(ctx, JS_GetPropertyStr(ctx, new_target, "'data"));
        if (JS_IsException(data))
        {
            throw JsException();
        }
        cpo::uno::Reference td(static_cast<cpo::reflection::XStructTypeDescription*>(
            JS_GetOpaque(data, getRuntimeData(ctx)->structClassId)));
        int argIdx = 0;
        auto const params = td->getTypeParameters();
        std::vector<cpo::uno::Type> typeArgs;
        OUStringBuffer buf(td->getName());
        if (params.hasElements())
        {
            assert(!td->getBaseType());
            if (argc < 1)
            {
                JS_ThrowSyntaxError(ctx, "TODO: MISSING TYPE ARGUMENTS");
                throw JsException();
            }
            if (!JS_IsArray(argv[0]))
            {
                JS_ThrowTypeError(ctx, "TODO: BAD TYPE ARGUMENTS");
                throw JsException();
            }
            ValueRef len1(ctx, JS_GetPropertyStr(ctx, argv[0], "length"));
            if (JS_IsException(len1))
            {
                throw JsException();
            }
            std::int64_t len2;
            auto const e = JS_ToInt64(ctx, &len2, len1);
            if (e != 0)
            {
                throw JsException();
            }
            if (len2 != params.getLength())
            {
                JS_ThrowTypeError(ctx, "TODO: BAD TYPE ARGUMENTS");
                throw JsException();
            }
            buf.append('<');
            for (std::int64_t i = 0; i != len2; ++i)
            {
                if (i != 0)
                {
                    buf.append(',');
                }
                ValueRef arg(ctx, JS_GetPropertyInt64(ctx, argv[0], i));
                if (JS_IsException(arg))
                {
                    throw JsException();
                }
                if (JS_GetClassID(arg) != getRuntimeData(ctx)->typeClassId)
                {
                    JS_ThrowTypeError(ctx, "TODO: BAD TYPE ARGUMENT");
                    throw JsException();
                }
                cpo::uno::Type argType(static_cast<typelib_TypeDescriptionReference*>(
                    JS_GetOpaque(arg, getRuntimeData(ctx)->typeClassId)));
                switch (argType.getTypeClass())
                {
                    case cpo::uno::TypeClass_VOID:
                    case cpo::uno::TypeClass_UNSIGNED_SHORT:
                    case cpo::uno::TypeClass_UNSIGNED_LONG:
                    case cpo::uno::TypeClass_UNSIGNED_HYPER:
                    case cpo::uno::TypeClass_EXCEPTION:
                        JS_ThrowTypeError(ctx, "TODO: BAD TYPE ARGUMENT");
                        throw JsException();
                    default:
                        break;
                }
                typeArgs.push_back(argType);
                buf.append(argType.getTypeName());
            }
            buf.append('>');
            ++argIdx;
        }
        cpo::uno::Type type(cpo::uno::TypeClass_STRUCT, buf.makeStringAndClear());
        ValueRef proto(ctx, JS_GetPropertyStr(ctx, new_target, "prototype"));
        if (JS_IsException(proto))
        {
            throw JsException();
        }
        ValueRef obj(ctx, JS_NewObjectProtoClass(ctx, proto, getRuntimeData(ctx)->compoundClassId));
        if (JS_IsException(obj))
        {
            throw JsException();
        }
        JS_SetOpaque(obj, typeAcquire(type));
#if defined DBG_UTIL
        getRuntimeData(ctx)->toFinalize.inc();
#endif
        for (cpo::uno::Reference<cpo::reflection::XCompoundTypeDescription> ctd(
                 td, cpo::uno::UNO_QUERY_THROW);
             ;)
        {
            auto const memberNames = ctd->getMemberNames();
            auto const memberTypes = ctd->getMemberTypes();
            assert(memberNames.getLength() == memberTypes.getLength());
            for (sal_Int32 i = 0; i != memberNames.getLength(); ++i)
            {
                auto const name = memberNames[i].toUtf8();
                AtomRef const a(ctx, JS_NewAtomLen(ctx, name.getStr(), name.getLength()));
                assert(a != JS_ATOM_NULL); //TODO
                ValueRef val(ctx);
                int has = 0;
                if (argc > argIdx)
                {
                    has = JS_HasProperty(ctx, argv[argIdx], a);
                    if (has == -1)
                    {
                        throw JsException();
                    }
                    if (has == 1)
                    {
                        val = JS_GetProperty(ctx, argv[argIdx], a);
                        if (JS_IsException(val))
                        {
                            throw JsException();
                        }
                    }
                }
                if (has == 0)
                {
                    cpo::uno::Type memType;
                    if (memberTypes[i]->getTypeClass() == cpo::uno::TypeClass_UNKNOWN)
                    {
                        sal_Int32 j = 0;
                        for (auto const& param : params)
                        {
                            if (memberTypes[i]->getName() == param)
                            {
                                break;
                            }
                            ++j;
                        }
                        assert(o3tl::make_unsigned(j) < typeArgs.size());
                        memType = typeArgs[j];
                    }
                    else
                    {
                        memType = cpo::uno::Type(memberTypes[i]->getTypeClass(),
                                                 memberTypes[i]->getName());
                    }
                    val = createDefaultValue(ctx, memType);
                }
                JS_SetProperty(ctx, obj, a, val.release());
            }
            auto const base = ctd->getBaseType();
            if (!base.is())
            {
                break;
            }
            ctd.set(base, cpo::uno::UNO_QUERY_THROW);
        }
        return obj.release();
    });
}

void exceptionFinalizer(JSRuntime* rt, JSValueConst val)
{
#if defined DBG_UTIL
    getRuntimeData(rt)->toFinalize.dec();
#endif
    typelib_typedescriptionreference_release(static_cast<typelib_TypeDescriptionReference*>(
        JS_GetOpaque(val, getRuntimeData(rt)->exceptionClassId)));
}

JSValue exceptionCtor(JSContext* ctx, JSValueConst new_target, int argc, JSValueConst* argv)
{
    return callFromJs(ctx, [ctx, new_target, argc, argv] {
        ValueRef data(ctx, JS_GetPropertyStr(ctx, new_target, "'data"));
        if (JS_IsException(data))
        {
            throw JsException();
        }
        cpo::uno::Type const type(static_cast<typelib_TypeDescriptionReference*>(
            JS_GetOpaque(data, getRuntimeData(ctx)->exceptionClassId)));
        cpo::uno::TypeDescription desc(type);
        auto compDesc = reinterpret_cast<typelib_CompoundTypeDescription const*>(desc.get());
        ValueRef proto(ctx, JS_GetPropertyStr(ctx, new_target, "prototype"));
        if (JS_IsException(proto))
        {
            throw JsException();
        }
        ValueRef obj(ctx, JS_NewObjectProtoClass(ctx, proto, getRuntimeData(ctx)->compoundClassId));
        if (JS_IsException(obj))
        {
            throw JsException();
        }
        JS_SetOpaque(obj, typeAcquire(type));
#if defined DBG_UTIL
        getRuntimeData(ctx)->toFinalize.inc();
#endif
        for (;;)
        {
            for (sal_Int32 i = 0; i != compDesc->nMembers; ++i)
            {
                auto const name = compoundMemberName(compDesc, i);
                AtomRef const a(ctx, JS_NewAtomLen(ctx, name.getStr(), name.getLength()));
                assert(a != JS_ATOM_NULL); //TODO
                ValueRef val(ctx);
                int has = 0;
                if (argc >= 1)
                {
                    has = JS_HasProperty(ctx, argv[0], a);
                    if (has == -1)
                    {
                        throw JsException();
                    }
                    if (has == 1)
                    {
                        val = JS_GetProperty(ctx, argv[0], a);
                        if (JS_IsException(val))
                        {
                            throw JsException();
                        }
                    }
                }
                if (has == 0)
                {
                    val = createDefaultValue(ctx, compDesc->ppTypeRefs[i]);
                }
                JS_SetProperty(ctx, obj, a, val.release());
            }
            compDesc = compDesc->pBaseTypeDescription;
            if (compDesc == nullptr)
            {
                break;
            }
        }
        addCurrentStack(ctx, obj);
        return obj.release();
    });
}

void interfaceFinalizer(JSRuntime* rt, JSValueConst val)
{
#if defined DBG_UTIL
    getRuntimeData(rt)->toFinalize.dec();
#endif
    typelib_typedescriptionreference_release(static_cast<typelib_TypeDescriptionReference*>(
        JS_GetOpaque(val, getRuntimeData(rt)->interfaceClassId)));
}

struct CtorData
{
    OUString service;
    cpo::uno::Reference<cpo::reflection::XServiceConstructorDescription> ctor;
};

void ctorFinalizer(JSRuntime* rt, JSValueConst val)
{
#if defined DBG_UTIL
    getRuntimeData(rt)->toFinalize.dec();
#endif
    delete static_cast<CtorData*>(JS_GetOpaque(val, getRuntimeData(rt)->ctorClassId));
}

JSValue createService(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv, int,
                      JSValueConst* func_data)
{
    return callFromJs(ctx, [ctx, argc, argv, func_data] {
        auto const data
            = static_cast<CtorData*>(JS_GetOpaque(func_data[0], getRuntimeData(ctx)->ctorClassId));
        auto const params = data->ctor->getParameters();
        auto const variadic
            = params.hasElements() && params[params.getLength() - 1]->isRestParameter();
        if (variadic ? (argc < params.getLength()) : (argc != params.getLength() + 1))
        {
            JS_ThrowSyntaxError(ctx, "TODO: BAD NUMBER OF ARGUMENTS");
            throw JsException();
        }
        cpo::uno::Reference<cpo::uno::XComponentContext> context(
            fromJs(ctx, cppu::UnoType<cpo::uno::XComponentContext>::get(), argv[0]),
            cpo::uno::UNO_QUERY_THROW);
        cpo::uno::Sequence<cpo::uno::Any> args(argc - 1);
        for (sal_Int32 i = 0; i != params.getLength(); ++i)
        {
            assert(params[i]->isIn());
            assert(!params[i]->isOut());
            if (params[i]->isRestParameter())
            {
                assert(i == params.getLength() - 1);
                for (sal_Int32 j = i; j != argc - 1; ++j)
                {
                    args.getArray()[j] = fromJs(ctx,
                                                cpo::uno::Type(params[i]->getType()->getTypeClass(),
                                                               params[i]->getType()->getName()),
                                                argv[j + 1]);
                }
            }
            else
            {
                args.getArray()[i] = fromJs(ctx,
                                            cpo::uno::Type(params[i]->getType()->getTypeClass(),
                                                           params[i]->getType()->getName()),
                                            argv[i + 1]);
            }
        }
        cpo::uno::Reference<cpo::uno::XInterface> ifc(
            data->ctor->isDefaultConstructor()
                ? context->getServiceManager()->createInstanceWithContext(data->service, context)
                : context->getServiceManager()->createInstanceWithArgumentsAndContext(
                      data->service, args, context),
            cpo::uno::UNO_SET_THROW);
        return toJs(ctx, cpo::uno::Any(ifc)).release();
    });
}

void singletonFinalizer(JSRuntime* rt, JSValueConst val)
{
#if defined DBG_UTIL
    getRuntimeData(rt)->toFinalize.dec();
#endif
    rtl_uString_release(
        static_cast<rtl_uString*>(JS_GetOpaque(val, getRuntimeData(rt)->singletonClassId)));
}

JSValue getSingleton(JSContext* ctx, JSValueConst, [[maybe_unused]] int argc, JSValueConst* argv, int,
                     JSValueConst* func_data)
{
    assert(argc >= 1);
    return callFromJs(ctx, [ctx, argv, func_data] {
        auto const s = static_cast<rtl_uString*>(
            JS_GetOpaque(func_data[0], getRuntimeData(ctx)->singletonClassId));
        cpo::uno::Reference<cpo::uno::XComponentContext> context(
            fromJs(ctx, cppu::UnoType<cpo::uno::XComponentContext>::get(), argv[0]),
            cpo::uno::UNO_QUERY_THROW);
        cpo::uno::Reference<cpo::uno::XInterface> ifc(
            context->getValueByName("/singletons/" + OUString::unacquired(&s)),
            cpo::uno::UNO_QUERY_THROW);
        return toJs(ctx, cpo::uno::Any(ifc)).release();
    });
}

void moduleFinalizer(JSRuntime* rt, JSValueConst val)
{
#if defined DBG_UTIL
    getRuntimeData(rt)->toFinalize.dec();
#endif
    rtl_uString_release(
        static_cast<rtl_uString*>(JS_GetOpaque(val, getRuntimeData(rt)->moduleClassId)));
}

JSValue moduleGetProperty(JSContext* ctx, JSValueConst obj, JSAtom atom, JSValueConst receiver)
{
    ValueRef const v(ctx, JS_AtomToString(ctx, atom));
    if (!JS_IsString(v))
    {
        return JS_UNDEFINED;
    }
    auto const s = static_cast<rtl_uString*>(JS_GetOpaque(obj, getRuntimeData(ctx)->moduleClassId));
    OUStringBuffer buf(OUString::unacquired(&s));
    if (!buf.isEmpty())
    {
        buf.append('.');
    }
    try {
        buf.append(atomName(ctx, atom));
    } catch (JsException) {
        return JS_EXCEPTION;
    }
    auto id = buf.makeStringAndClear();
    if (comphelper::isLegacyUnoApi(id) && !comphelper::isLegacyApiWarningSuppressed())
    {
        getRuntimeData(ctx)->usedLegacyUnoApi = true;
        SAL_INFO(
            "jsuno.legacyapi",
            "legacy UNO API " << id << " at " << getRuntimeData(ctx)->source << ":"
                << getRuntimeData(ctx)->line);
    }
    cpo::uno::Reference<css::container::XHierarchicalNameAccess> mgr(
        comphelper::getProcessComponentContext()->getValueByName(
            u"/singletons/cpo.reflection.theTypeDescriptionManager"_ustr),
        cpo::uno::UNO_QUERY_THROW);
    if (!mgr->hasByHierarchicalName(id))
    {
        // Backwards-compatibility support for the com.sun.star -> cpo renaming:
        OUString rest;
        if (!id.startsWith(u"com.sun.star.", &rest)) {
            return JS_UNDEFINED;
        }
        OUString const newId = "cpo." + rest;
        if (!mgr->hasByHierarchicalName(newId)) {
            return JS_UNDEFINED;
        }
        id = newId;
    }
    cpo::uno::Reference<cpo::reflection::XTypeDescription> td(mgr->getByHierarchicalName(id),
                                                              cpo::uno::UNO_QUERY_THROW);
    auto const tc = td->getTypeClass();
    ValueRef val(ctx);
    switch (tc)
    {
        case cpo::uno::TypeClass_ENUM:
        {
            cpo::uno::Type type(tc, id);
            val = JS_NewObjectClass(ctx, getRuntimeData(ctx)->enumClassId);
            [[maybe_unused]] auto e = JS_SetOpaque(val, typeAcquire(type));
            assert(e == 0); //TODO
#if defined DBG_UTIL
            getRuntimeData(ctx)->toFinalize.inc();
#endif
            cpo::uno::TypeDescription desc(type);
            auto const enumDesc = reinterpret_cast<typelib_EnumTypeDescription const*>(desc.get());
            for (sal_Int32 i = 0; i != enumDesc->nEnumValues; ++i)
            {
                ValueRef val2(ctx, JS_NewObjectClass(ctx, getRuntimeData(ctx)->enumeratorClassId));
                e = JS_SetOpaque(
                    val2, new EnumeratorData{ type, enumDesc->pEnumValues[i],
                                              OUString::unacquired(&enumDesc->ppEnumNames[i]) });
                assert(e == 0); //TODO
#if defined DBG_UTIL
                getRuntimeData(ctx)->toFinalize.inc();
#endif
                JS_SetPropertyStr(ctx, val,
                                  OUString::unacquired(&enumDesc->ppEnumNames[i]).toUtf8().getStr(),
                                  val2.release());
            }
            break;
        }
        case cpo::uno::TypeClass_STRUCT:
        {
            cpo::uno::Reference<cpo::reflection::XStructTypeDescription> std(
                td, cpo::uno::UNO_QUERY_THROW);
            assert(!std->getTypeArguments().hasElements());
            ValueRef proto(ctx, JS_NewObject(ctx));
            assert(!JS_IsException(proto)); //TODO
            val = JS_NewCFunction2(ctx, structCtor, "TODO", 0, JS_CFUNC_constructor, 0);
            assert(!JS_IsException(val)); //TODO
            JS_SetConstructor(ctx, val, proto);
            ValueRef data(ctx, JS_NewObjectClass(ctx, getRuntimeData(ctx)->structClassId));
            [[maybe_unused]] auto const e = JS_SetOpaque(data, std.get());
            assert(e == 0); //TODO
            std->acquire();
#if defined DBG_UTIL
            getRuntimeData(ctx)->toFinalize.inc();
#endif
            JS_DefinePropertyValueStr(ctx, val, "'data", data.release(), 0);
            break;
        }
        case cpo::uno::TypeClass_EXCEPTION:
        {
            ValueRef proto(ctx, JS_NewObject(ctx));
            assert(!JS_IsException(proto)); //TODO
            static JSCFunctionListEntry const functions[] = {
                JS_CFUNC_DEF("toString", 0, exceptionToString)};
            JS_SetPropertyFunctionList(ctx, proto, functions, std::size(functions));
            val = JS_NewCFunction2(ctx, exceptionCtor, "TODO", 0, JS_CFUNC_constructor, 0);
            assert(!JS_IsException(val)); //TODO
            JS_SetConstructor(ctx, val, proto);
            ValueRef data(ctx, JS_NewObjectClass(ctx, getRuntimeData(ctx)->exceptionClassId));
            [[maybe_unused]] auto const e = JS_SetOpaque(data, typeAcquire(cpo::uno::Type(tc, id)));
            assert(e == 0); //TODO
#if defined DBG_UTIL
            getRuntimeData(ctx)->toFinalize.inc();
#endif
            JS_DefinePropertyValueStr(ctx, val, "'data", data.release(), 0);
            break;
        }
        case cpo::uno::TypeClass_INTERFACE:
        {
            val = JS_NewObjectClass(ctx, getRuntimeData(ctx)->interfaceClassId);
            [[maybe_unused]] auto const e = JS_SetOpaque(val, typeAcquire(cpo::uno::Type(tc, id)));
            assert(e == 0); //TODO
#if defined DBG_UTIL
            getRuntimeData(ctx)->toFinalize.inc();
#endif
            break;
        }
        case cpo::uno::TypeClass_MODULE:
        {
            val = JS_NewObjectClass(ctx, getRuntimeData(ctx)->moduleClassId);
            [[maybe_unused]] auto const e = JS_SetOpaque(val, stringAcquire(id));
            assert(e == 0); //TODO
#if defined DBG_UTIL
            getRuntimeData(ctx)->toFinalize.inc();
#endif
            break;
        }
        case cpo::uno::TypeClass_CONSTANTS:
        {
            val = JS_NewObject(ctx);
            if (JS_IsException(val))
            {
                throw JsException();
            }
            cpo::uno::Reference<cpo::reflection::XConstantsTypeDescription> cstd(
                td, cpo::uno::UNO_QUERY_THROW);
            for (auto const& ctd : cstd->getConstants())
            {
                ValueRef con = toJs(ctx, ctd->getConstantValue());
                auto const name = ctd->getName();
                auto const n = name.lastIndexOf('.');
                if (JS_SetPropertyStr(ctx, val, name.copy(n + 1).toUtf8().getStr(), con.release())
                    == -1)
                {
                    throw JsException();
                }
            }
            break;
        }
        case cpo::uno::TypeClass_SERVICE:
        {
            cpo::uno::Reference<cpo::reflection::XServiceTypeDescription2> std(
                td, cpo::uno::UNO_QUERY_THROW);
            if (!std->isSingleInterfaceBased())
            {
                return JS_UNDEFINED;
            }
            val = JS_NewObject(ctx);
            if (JS_IsException(val))
            {
                throw JsException();
            }
            for (auto const& ctor : std->getConstructors())
            {
                ValueRef data(ctx, JS_NewObjectClass(ctx, getRuntimeData(ctx)->ctorClassId));
                [[maybe_unused]] auto const e = JS_SetOpaque(data, new CtorData{ id, ctor });
                assert(e == 0); //TODO
#if defined DBG_UTIL
                getRuntimeData(ctx)->toFinalize.inc();
#endif
                ValueRef fun(ctx, JS_NewCFunctionData(ctx, createService,
                                                      ctor->getParameters().getLength() + 1, 0, 1,
                                                      data.ptr()));
                if (JS_IsException(fun))
                {
                    throw JsException();
                }
                if (JS_SetPropertyStr(
                        ctx, val,
                        ctor->isDefaultConstructor() ? "create" : ctor->getName().toUtf8().getStr(),
                        fun.release())
                    == -1)
                {
                    throw JsException();
                }
            }
            break;
        }
        case cpo::uno::TypeClass_SINGLETON:
        {
            ValueRef data(ctx, JS_NewObjectClass(ctx, getRuntimeData(ctx)->singletonClassId));
            [[maybe_unused]] auto const e = JS_SetOpaque(data, stringAcquire(id));
            assert(e == 0); //TODO
#if defined DBG_UTIL
            getRuntimeData(ctx)->toFinalize.inc();
#endif
            val = JS_NewCFunctionData(ctx, getSingleton, 1, 0, 1, data.ptr());
            if (JS_IsException(val))
            {
                throw JsException();
            }
            break;
        }
        case cpo::uno::TypeClass_TYPEDEF:
            return JS_UNDEFINED;
        default:
            O3TL_UNREACHABLE;
    }
    JS_SetProperty(ctx, receiver, atom, val.dup());
    return val.release();
}

ValueRef getUnoidlRepresentation(JSContext* ctx, std::u16string_view id)
{
    auto const suppression = comphelper::suppressLegacyApiWarning();
    ValueRef const global(ctx, JS_GetGlobalObject(ctx));
    ValueRef const uno(ctx, JS_GetPropertyStr(ctx, global, "uno"));
    assert(JS_IsObject(uno));
    ValueRef obj(ctx, JS_GetPropertyStr(ctx, uno, "idl"));
    assert(JS_IsObject(obj));
    std::size_t idx = 0;
    do
    {
        ValueRef next(
            ctx,
            JS_GetPropertyStr(ctx, obj, OUString(o3tl::getToken(id, u'.', idx)).toUtf8().getStr()));
        assert(JS_IsObject(next)); //TODO
        obj = std::move(next);
    } while (idx != std::u16string_view::npos);
    return obj;
}

ValueRef createDefaultValue(JSContext* ctx, cpo::uno::Type const& type)
{
    switch (type.getTypeClass())
    {
        case cpo::uno::TypeClass_BOOLEAN:
            return ValueRef(ctx, JS_NewBool(ctx, false));
        case cpo::uno::TypeClass_BYTE:
        case cpo::uno::TypeClass_SHORT:
        case cpo::uno::TypeClass_UNSIGNED_SHORT:
        case cpo::uno::TypeClass_LONG:
        case cpo::uno::TypeClass_UNSIGNED_LONG:
        case cpo::uno::TypeClass_FLOAT:
        case cpo::uno::TypeClass_DOUBLE:
            return ValueRef(ctx, JS_NewInt32(ctx, 0));
        case cpo::uno::TypeClass_HYPER:
        case cpo::uno::TypeClass_UNSIGNED_HYPER:
            return ValueRef(ctx, JS_NewBigInt64(ctx, 0));
        case cpo::uno::TypeClass_CHAR:
            return ValueRef(ctx, JS_NewStringLen(ctx, "\0", 1));
        case cpo::uno::TypeClass_STRING:
            return ValueRef(ctx, JS_NewString(ctx, ""));
        case cpo::uno::TypeClass_TYPE:
            return mapTypeToJs(ctx, cppu::UnoType<void>::get());
        case cpo::uno::TypeClass_ANY:
            return ValueRef(ctx, JS_UNDEFINED);
        case cpo::uno::TypeClass_SEQUENCE:
            return ValueRef(ctx, JS_NewArray(ctx));
        case cpo::uno::TypeClass_ENUM:
        {
            cpo::uno::TypeDescription desc(type);
            auto const enumDesc = reinterpret_cast<typelib_EnumTypeDescription const*>(desc.get());
            auto val = getUnoidlRepresentation(
                ctx, Concat2View(type.getTypeName() + "."
                                 + OUString::unacquired(&enumDesc->ppEnumNames[0])));
            assert(JS_GetClassID(val) == getRuntimeData(ctx)->enumeratorClassId); //TODO
            return val;
        }
        case cpo::uno::TypeClass_STRUCT:
        {
            if (getOptionalType(type)) {
                return ValueRef(ctx, JS_NULL);
            }
            auto const id = type.getTypeName();
            auto n = id.indexOf('<');
            auto const rep = getUnoidlRepresentation(ctx, n == -1 ? id : id.subView(0, n));
            ValueRef val(ctx);
            if (n == -1)
            {
                val = JS_CallConstructor(ctx, rep, 0, nullptr);
                if (JS_IsException(val))
                {
                    throw JsException();
                }
            }
            else
            {
                ValueRef args(ctx, JS_NewArray(ctx));
                if (JS_IsException(args))
                {
                    throw JsException();
                }
                std::uint32_t arg = 0;
                assert(id.endsWith(">"));
                sal_Int32 nest = 0;
                ++n;
                cpo::uno::Reference<css::container::XHierarchicalNameAccess> mgr(
                    comphelper::getProcessComponentContext()->getValueByName(
                        u"/singletons/cpo.reflection.theTypeDescriptionManager"_ustr),
                    cpo::uno::UNO_QUERY_THROW);
                for (sal_Int32 i = n;; ++i)
                {
                    if (i == id.getLength() - 1 || (nest == 0 && id[i] == ','))
                    {
                        assert(nest == 0);
                        cpo::uno::Reference<cpo::reflection::XTypeDescription> td(
                            mgr->getByHierarchicalName(id.copy(n, i - n)),
                            cpo::uno::UNO_QUERY_THROW);
                        if (JS_SetPropertyUint32(
                                ctx, args, arg++,
                                mapTypeToJs(ctx, cpo::uno::Type(td->getTypeClass(), td->getName()))
                                    .release())
                            == -1)
                        {
                            throw JsException();
                        }
                        if (i == id.getLength() - 1)
                        {
                            break;
                        }
                        n = i + 1;
                    }
                    else if (id[i] == '<')
                    {
                        ++nest;
                    }
                    else if (id[i] == '>')
                    {
                        assert(nest != 0);
                        --nest;
                    }
                }
                val = JS_CallConstructor(ctx, rep, 1, args.ptr());
                if (JS_IsException(val))
                {
                    throw JsException();
                }
            }
            return val;
        }
        case cpo::uno::TypeClass_INTERFACE:
            return ValueRef(ctx, JS_NULL);
        default:
            O3TL_UNREACHABLE;
    }
}

JSValue unoAny(JSContext* ctx, JSValueConst new_target, int argc, JSValueConst* argv)
{
    return callFromJs(ctx, [ctx, new_target, argc, argv] {
        assert(argc >= 1);
        ValueRef proto(ctx, JS_GetPropertyStr(ctx, new_target, "prototype"));
        if (JS_IsException(proto))
        {
            throw JsException();
        }
        ValueRef obj(ctx, JS_NewObjectProto(ctx, proto));
        if (JS_IsException(obj))
        {
            throw JsException();
        }
        JS_SetPropertyStr(ctx, obj, "type", JS_DupValue(ctx, argv[0]));
        JS_SetPropertyStr(ctx, obj, "val", argc == 1 ? JS_UNDEFINED : JS_DupValue(ctx, argv[1]));
        return obj.release();
    });
}

cpo::uno::Any fromJsString(JSContext* ctx, JSValueConst val)
{
    std::size_t n;
    UniqueCString16 const p(ctx, JS_ToCStringLenUTF16(ctx, &n, val));
    if (p.get() == nullptr)
    {
        throw JsException();
    }
    if (n > std::numeric_limits<sal_Int32>::max())
    {
        JS_ThrowRangeError(ctx, "Bad UNO string value");
        throw JsException();
    }
    for (std::size_t i = 0; i != n; ++i) {
        auto const c = p.get()[i];
        if (rtl::isHighSurrogate(c) && i + 1 != n && rtl::isLowSurrogate(p.get()[i + 1])) {
            ++i;
        } else if (rtl::isSurrogate(c)) {
            JS_ThrowRangeError(ctx, "Bad UNO string value");
            throw JsException();
        }
    }
    OUString s(p.get(), n);
    return cpo::uno::Any(s);
}

cpo::uno::Any fromJsSequence(JSContext* ctx, cpo::uno::Type const& type, JSValueConst val)
{
    if (!JS_IsArray(val) && JS_GetTypedArrayType(val) == -1)
    {
        JS_ThrowTypeError(ctx, "TODO: BAD UNO SEQUENCE VALUE");
        throw JsException();
    }
    ValueRef len1(ctx, JS_GetPropertyStr(ctx, val, "length"));
    if (JS_IsException(len1))
    {
        throw JsException();
    }
    std::int64_t len2;
    auto const e = JS_ToInt64(ctx, &len2, len1);
    if (e != 0)
    {
        throw JsException();
    }
    if (len2 < 0 || len2 > std::numeric_limits<sal_Int32>::max())
    {
        JS_ThrowTypeError(ctx, "TODO: BAD UNO SEQUENCE VALUE");
        throw JsException();
    }
    cpo::uno::TypeDescription desc(type);
    cpo::uno::TypeDescription elemDesc(
        reinterpret_cast<typelib_IndirectTypeDescription const*>(desc.get())->pType);
    uno_Sequence* seq;
    uno_sequence_construct(&seq, desc.get(), nullptr, len2, cpo::uno::cpp_acquire);
    for (std::int64_t i = 0; i != len2; ++i)
    {
        ValueRef elem(ctx, JS_GetPropertyInt64(ctx, val, i));
        if (JS_IsException(elem))
        {
            uno_type_sequence_destroy(seq, desc.get()->pWeakRef, cpo::uno::cpp_release);
            throw JsException();
        }
        auto const any = fromJs(ctx, elemDesc.get()->pWeakRef, elem);
        uno_copyData(
            seq->elements + (i * elemDesc.get()->nSize),
            const_cast<void*>(type == cppu::UnoType<cpo::uno::Sequence<cpo::uno::Any>>::get()
                                  ? &any
                                  : any.getValue()),
            elemDesc.get(), cpo::uno::cpp_acquire);
    }
    return { &seq, type };
}

cpo::uno::Any fromJsEnum(JSContext* ctx, JSValueConst val)
{
    if (JS_GetClassID(val) != getRuntimeData(ctx)->enumeratorClassId)
    {
        JS_ThrowTypeError(ctx, "TODO: BAD UNO ENUM VALUE");
        throw JsException();
    }
    auto const data = static_cast<EnumeratorData const*>(
        JS_GetOpaque(val, getRuntimeData(ctx)->enumeratorClassId));
    return { &data->value, data->type };
}

cpo::uno::Any fromJsInterface(JSContext* ctx, cpo::uno::Type const& type, JSValueConst val)
{
    if (JS_IsNull(val))
    {
        return { nullptr, type };
    }
    if (JS_GetClassID(val) != getRuntimeData(ctx)->wrapperClassId)
    {
        JS_ThrowTypeError(ctx, "TODO: BAD UNO ENUM VALUE");
        throw JsException();
    }
    auto const a = cpo::uno::Reference(static_cast<cpo::uno::XInterface*>(
                                           JS_GetOpaque(val, getRuntimeData(ctx)->wrapperClassId)))
                       ->queryInterface(type);
    if (!a.hasValue())
    {
        JS_ThrowTypeError(ctx, "TODO: BAD UNO INTERFACE VALUE");
        throw JsException();
    }
    return a;
}

cpo::uno::Any fromJs(JSContext* ctx, cpo::uno::Type const& type, JSValueConst val)
{
    switch (type.getTypeClass())
    {
        case cpo::uno::TypeClass_VOID:
            return {};
        case cpo::uno::TypeClass_BOOLEAN:
        {
            auto const n = JS_ToBool(ctx, val);
            assert(n != -1);
            return cpo::uno::Any(n == 1);
        }
        case cpo::uno::TypeClass_BYTE:
        {
            double n;
            auto const e = JS_ToFloat64(ctx, &n, val);
            if (e != 0)
            {
                throw JsException();
            }
            n = std::trunc(n);
            if (std::isnan(n) || n < SAL_MIN_INT8 || n > SAL_MAX_UINT8)
            {
                JS_ThrowRangeError(ctx, "Bad UNO byte val %f", n);
                throw JsException();
            }
            return cpo::uno::Any(static_cast<sal_Int8>(n <= SAL_MAX_INT8 ? n : n - 256));
        }
        case cpo::uno::TypeClass_SHORT:
        {
            double n;
            auto const e = JS_ToFloat64(ctx, &n, val);
            if (e != 0)
            {
                throw JsException();
            }
            n = std::trunc(n);
            if (std::isnan(n) || n < SAL_MIN_INT16 || n > SAL_MAX_INT16)
            {
                JS_ThrowRangeError(ctx, "Bad UNO short value %f", n);
                throw JsException();
            }
            return cpo::uno::Any(static_cast<sal_Int16>(n));
        }
        case cpo::uno::TypeClass_UNSIGNED_SHORT:
        {
            double n;
            auto const e = JS_ToFloat64(ctx, &n, val);
            if (e != 0)
            {
                throw JsException();
            }
            n = std::trunc(n);
            if (std::isnan(n) || n < 0 || n > SAL_MAX_UINT16)
            {
                JS_ThrowRangeError(ctx, "Bad UNO unsigned short value %f", n);
                throw JsException();
            }
            return cpo::uno::Any(static_cast<sal_uInt16>(n));
        }
        case cpo::uno::TypeClass_LONG:
        {
            double n;
            auto const e = JS_ToFloat64(ctx, &n, val);
            if (e != 0)
            {
                throw JsException();
            }
            n = std::trunc(n);
            if (std::isnan(n) || n < SAL_MIN_INT32 || n > SAL_MAX_INT32)
            {
                JS_ThrowRangeError(ctx, "Bad UNO long value %f", n);
                throw JsException();
            }
            return cpo::uno::Any(static_cast<sal_Int32>(n));
        }
        case cpo::uno::TypeClass_UNSIGNED_LONG:
        {
            double n;
            auto const e = JS_ToFloat64(ctx, &n, val);
            if (e != 0)
            {
                throw JsException();
            }
            n = std::trunc(n);
            if (std::isnan(n) || n < 0 || n > SAL_MAX_UINT32)
            {
                JS_ThrowRangeError(ctx, "Bad UNO unsigned long value %f", n);
                throw JsException();
            }
            return cpo::uno::Any(static_cast<sal_uInt32>(n));
        }
        case cpo::uno::TypeClass_HYPER:
        {
            ValueRef const check(ctx, JS_Eval(ctx,
                                              RTL_CONSTASCII_STRINGPARAM(
                                                  "(v) => v >= -(2n ** 63n) && v < 2n ** 63n"),
                                              "<input>", JS_EVAL_TYPE_GLOBAL));
            ValueRef const res(ctx, JS_Call(ctx, check, JS_NULL, 1, &val));
            if (JS_IsException(res))
            {
                throw JsException();
            }
            auto const ok = JS_ToBool(ctx, res);
            assert(ok != -1);
            if (ok == 0)
            {
                JS_ThrowRangeError(ctx, "Bad UNO hyper value");
                throw JsException();
            }
            std::int64_t n;
            [[maybe_unused]] auto const e = JS_ToBigInt64(ctx, &n, val);
            assert(e == 0);
            return cpo::uno::Any(static_cast<sal_Int64>(n));
        }
        case cpo::uno::TypeClass_UNSIGNED_HYPER:
        {
            ValueRef const check(
                ctx, JS_Eval(ctx, RTL_CONSTASCII_STRINGPARAM("(v) => v >= 0n && v < 2n ** 64n"),
                             "<input>", JS_EVAL_TYPE_GLOBAL));
            ValueRef const res(ctx, JS_Call(ctx, check, JS_NULL, 1, &val));
            if (JS_IsException(res))
            {
                throw JsException();
            }
            auto const ok = JS_ToBool(ctx, res);
            assert(ok != -1);
            if (ok == 0)
            {
                JS_ThrowRangeError(ctx, "Bad UNO unsigned hyper value");
                throw JsException();
            }
            std::uint64_t n;
            [[maybe_unused]] auto const e = JS_ToBigUint64(ctx, &n, val);
            assert(e == 0);
            return cpo::uno::Any(static_cast<sal_uInt64>(n));
        }
        case cpo::uno::TypeClass_FLOAT:
        {
            double n;
            auto const e = JS_ToFloat64(ctx, &n, val);
            if (e != 0)
            {
                throw JsException();
            }
            return cpo::uno::Any(static_cast<float>(n));
        }
        case cpo::uno::TypeClass_DOUBLE:
        {
            double n;
            auto const e = JS_ToFloat64(ctx, &n, val);
            if (e != 0)
            {
                throw JsException();
            }
            return cpo::uno::Any(n);
        }
        case cpo::uno::TypeClass_CHAR:
        {
            std::size_t n;
            UniqueCString16 const p(ctx, JS_ToCStringLenUTF16(ctx, &n, val));
            if (p.get() == nullptr)
            {
                throw JsException();
            }
            if (n != 1)
            {
                JS_ThrowRangeError(ctx, "Bad UNO char value");
                throw JsException();
            }
            auto const c = p.get()[0];
            return cpo::uno::Any(char16_t(c));
        }
        case cpo::uno::TypeClass_STRING:
            return fromJsString(ctx, val);
        case cpo::uno::TypeClass_TYPE:
            if (JS_GetClassID(val) != getRuntimeData(ctx)->typeClassId)
            {
                JS_ThrowTypeError(ctx, "TODO: BAD UNO TYPE VALUE");
                throw JsException();
            }
            return cpo::uno::Any(cpo::uno::Type(static_cast<typelib_TypeDescriptionReference*>(
                JS_GetOpaque(val, getRuntimeData(ctx)->typeClassId))));
        case cpo::uno::TypeClass_ANY:
            if (JS_IsUndefined(val))
            {
                return {};
            }
            if (JS_IsBool(val))
            {
                auto const b = JS_ToBool(ctx, val);
                if (b == -1)
                {
                    throw JsException();
                }
                return cpo::uno::Any(b == 1);
            }
            if (JS_IsNumber(val))
            {
                double n;
                [[maybe_unused]] auto const e = JS_ToFloat64(ctx, &n, val); //TODO
                assert(e == 0); //TODO
                if (n == std::trunc(n))
                {
                    if (n >= SAL_MIN_INT32 && n <= SAL_MAX_INT32)
                    {
                        return cpo::uno::Any(sal_Int32(n));
                    }
                    if (n >= 0 && n <= SAL_MAX_UINT32)
                    {
                        return cpo::uno::Any(sal_uInt32(n));
                    }
                }
                return cpo::uno::Any(n);
            }
            if (JS_IsBigInt(val))
            {
                ValueRef const check1(ctx, JS_Eval(ctx,
                                                   RTL_CONSTASCII_STRINGPARAM(
                                                       "(v) => v >= -(2n ** 63n) && v < 2n ** 63n"),
                                                   "<input>", JS_EVAL_TYPE_GLOBAL));
                ValueRef const res1(ctx, JS_Call(ctx, check1, JS_NULL, 1, &val));
                if (JS_IsException(res1))
                {
                    throw JsException();
                }
                auto const ok1 = JS_ToBool(ctx, res1);
                assert(ok1 != -1);
                if (ok1 == 1)
                {
                    std::int64_t n;
                    [[maybe_unused]] auto const e = JS_ToBigInt64(ctx, &n, val);
                    assert(e == 0);
                    return cpo::uno::Any(static_cast<sal_Int64>(n));
                }
                ValueRef const check2(
                    ctx, JS_Eval(ctx, RTL_CONSTASCII_STRINGPARAM("(v) => v >= 0n && v < 2n ** 64n"),
                                 "<input>", JS_EVAL_TYPE_GLOBAL));
                ValueRef const res2(ctx, JS_Call(ctx, check2, JS_NULL, 1, &val));
                if (JS_IsException(res2))
                {
                    throw JsException();
                }
                auto const ok2 = JS_ToBool(ctx, res2);
                assert(ok2 != -1);
                if (ok2 == 1)
                {
                    std::uint64_t n;
                    [[maybe_unused]] auto const e = JS_ToBigUint64(ctx, &n, val);
                    assert(e == 0);
                    return cpo::uno::Any(static_cast<sal_uInt64>(n));
                }
                JS_ThrowRangeError(ctx, "Bad BigInt UNO any value");
                throw JsException();
            }
            if (JS_IsString(val))
            {
                return fromJsString(ctx, val);
            }
            if (JS_IsArray(val))
            {
                return fromJsSequence(ctx, cppu::UnoType<cpo::uno::Sequence<cpo::uno::Any>>::get(),
                                      val);
            }
            if (JS_IsNull(val))
            {
                return cpo::uno::Any(cpo::uno::Reference<cpo::uno::XInterface>());
            }
            if (JS_IsObject(val))
            {
                if (JS_GetClassID(val) == getRuntimeData(ctx)->wrapperClassId)
                {
                    return fromJsInterface(ctx, cppu::UnoType<cpo::uno::XInterface>::get(), val);
                }
                if (JS_GetClassID(val) == getRuntimeData(ctx)->enumeratorClassId)
                {
                    return fromJsEnum(ctx, val);
                }
                if (JS_GetClassID(val) == getRuntimeData(ctx)->compoundClassId)
                {
                    return fromJs(ctx,
                                  cpo::uno::Type(static_cast<typelib_TypeDescriptionReference*>(
                                      JS_GetOpaque(val, getRuntimeData(ctx)->compoundClassId))),
                                  val);
                }
                if (JS_GetClassID(val) == getRuntimeData(ctx)->typeClassId)
                {
                    return cpo::uno::Any(
                        cpo::uno::Type(static_cast<typelib_TypeDescriptionReference*>(
                            JS_GetOpaque(val, getRuntimeData(ctx)->typeClassId))));
                }
                ValueRef const global(ctx, JS_GetGlobalObject(ctx));
                if (JS_IsException(global))
                {
                    throw JsException();
                }
                ValueRef const uno(ctx, JS_GetPropertyStr(ctx, global, "uno"));
                if (JS_IsException(uno))
                {
                    throw JsException();
                }
                ValueRef const anyCtor(ctx, JS_GetPropertyStr(ctx, uno, "Any"));
                if (JS_IsException(anyCtor))
                {
                    throw JsException();
                }
                auto const isAny = JS_IsInstanceOf(ctx, val, anyCtor);
                if (isAny == -1)
                {
                    throw JsException();
                }
                if (isAny == 1)
                {
                    ValueRef const anyType(ctx, JS_GetPropertyStr(ctx, val, "type"));
                    if (JS_IsException(anyType))
                    {
                        throw JsException();
                    }
                    ValueRef const anyVal(ctx, JS_GetPropertyStr(ctx, val, "val"));
                    if (JS_IsException(anyVal))
                    {
                        throw JsException();
                    }
                    if (JS_GetClassID(anyType) != getRuntimeData(ctx)->typeClassId)
                    {
                        JS_ThrowTypeError(ctx, "TODO: BAD ANY TYPE VALUE");
                        throw JsException();
                    }
                    return fromJs(ctx,
                                  cpo::uno::Type(static_cast<typelib_TypeDescriptionReference*>(
                                      JS_GetOpaque(anyType, getRuntimeData(ctx)->typeClassId))),
                                  anyVal);
                }
            }
            JS_ThrowRangeError(ctx, "TODO: BAD UNO ANY VALUE");
            throw JsException();
        case cpo::uno::TypeClass_SEQUENCE:
            return fromJsSequence(ctx, type, val);
        case cpo::uno::TypeClass_ENUM:
            return fromJsEnum(ctx, val);
        case cpo::uno::TypeClass_STRUCT:
        case cpo::uno::TypeClass_EXCEPTION:
        {
            ValueRef synthesizedOptional(ctx);
            JSValueConst effective;
            if (getOptionalType(type) && !isCompoundOfType(ctx, val, type)
                && !hasIsPresentProperty(ctx, val))
            {
                synthesizedOptional = ValueRef(ctx, JS_NewObject(ctx));
                if (JS_IsException(synthesizedOptional)) {
                    throw JsException();
                }
                auto const present = !(JS_IsNull(val) || JS_IsUndefined(val));
                if (JS_SetPropertyStr(
                        ctx, synthesizedOptional, "IsPresent", JS_NewBool(ctx, present))
                    == -1)
                {
                    throw JsException();
                }
                if (present
                    && JS_SetPropertyStr(
                           ctx, synthesizedOptional, "Value", JS_DupValue(ctx, val))
                       == -1)
                {
                    throw JsException();
                }
                effective = synthesizedOptional;
            } else {
                effective = val;
            }
            cpo::uno::TypeDescription desc(type);
            auto compDesc = reinterpret_cast<typelib_CompoundTypeDescription const*>(desc.get());
            std::vector<cpo::uno::Any> mems;
            for (;;)
            {
                for (sal_Int32 i = 0; i != compDesc->nMembers; ++i)
                {
                    auto const name = compoundMemberName(compDesc, i);
                    AtomRef const a(ctx, JS_NewAtomLen(ctx, name.getStr(), name.getLength()));
                    assert(a != JS_ATOM_NULL); //TODO
                    auto const has = JS_HasProperty(ctx, effective, a);
                    if (has == -1)
                    {
                        throw JsException();
                    }
                    if (has == 0)
                    {
                        if (compDesc->ppTypeRefs[i]->eTypeClass == typelib_TypeClass_ANY)
                        {
                            mems.emplace_back();
                        }
                        else
                        {
                            cpo::uno::TypeDescription memDesc(compDesc->ppTypeRefs[i]);
                            memDesc.makeComplete();
                            std::vector<char> buf(memDesc.get()->nSize, 0);
                            uno_constructData(buf.data(), memDesc.get());
                            mems.emplace_back(buf.data(), cpo::uno::Type(compDesc->ppTypeRefs[i]));
                            uno_destructData(buf.data(), memDesc.get(), cpo::uno::cpp_release);
                        }
                    }
                    else
                    {
                        ValueRef mem(ctx, JS_GetProperty(ctx, effective, a));
                        if (JS_IsException(mem))
                        {
                            throw JsException();
                        }
                        mems.push_back(fromJs(ctx, compDesc->ppTypeRefs[i], mem));
                    }
                }
                compDesc = compDesc->pBaseTypeDescription;
                if (compDesc == nullptr)
                {
                    break;
                }
            }
            auto const buf = rtl_allocateMemory(desc.get()->nSize);
            std::size_t mem = 0;
            for (compDesc = reinterpret_cast<typelib_CompoundTypeDescription const*>(desc.get());;)
            {
                for (sal_Int32 i = 0; i != compDesc->nMembers; ++i)
                {
                    cpo::uno::TypeDescription memDesc(compDesc->ppTypeRefs[i]);
                    uno_copyData(static_cast<std::byte*>(buf) + compDesc->pMemberOffsets[i],
                                 const_cast<void*>(compDesc->ppTypeRefs[i]->eTypeClass
                                                           == typelib_TypeClass_ANY
                                                       ? &mems[mem]
                                                       : mems[mem].getValue()),
                                 memDesc.get(), cpo::uno::cpp_acquire);
                    ++mem;
                }
                compDesc = compDesc->pBaseTypeDescription;
                if (compDesc == nullptr)
                {
                    break;
                }
            }
            return { buf, type };
        }
        case cpo::uno::TypeClass_INTERFACE:
            return fromJsInterface(ctx, type, val);
        default:
            O3TL_UNREACHABLE;
    }
}

ValueRef mapTypeToJs(JSContext* ctx, cpo::uno::Type const& type)
{
    switch (type.getTypeClass())
    {
        case cpo::uno::TypeClass_VOID:
        case cpo::uno::TypeClass_BOOLEAN:
        case cpo::uno::TypeClass_BYTE:
        case cpo::uno::TypeClass_SHORT:
        case cpo::uno::TypeClass_UNSIGNED_SHORT:
        case cpo::uno::TypeClass_LONG:
        case cpo::uno::TypeClass_UNSIGNED_LONG:
        case cpo::uno::TypeClass_HYPER:
        case cpo::uno::TypeClass_UNSIGNED_HYPER:
        case cpo::uno::TypeClass_FLOAT:
        case cpo::uno::TypeClass_DOUBLE:
        case cpo::uno::TypeClass_CHAR:
        case cpo::uno::TypeClass_STRING:
        case cpo::uno::TypeClass_TYPE:
        case cpo::uno::TypeClass_ANY:
        {
            ValueRef const global(ctx, JS_GetGlobalObject(ctx));
            ValueRef const uno(ctx, JS_GetPropertyStr(ctx, global, "uno"));
            assert(JS_IsObject(uno));
            ValueRef typeObj(ctx, JS_GetPropertyStr(ctx, uno, "type"));
            assert(JS_IsObject(typeObj));
            ValueRef val(ctx,
                         JS_GetPropertyStr(ctx, typeObj, type.getTypeName().toUtf8().getStr()));
            assert(JS_GetClassID(val) == getRuntimeData(ctx)->typeClassId); //TODO
            return val;
        }
        case cpo::uno::TypeClass_SEQUENCE:
        {
            cpo::uno::TypeDescription desc(type);
            cpo::uno::TypeDescription elemDesc(
                reinterpret_cast<typelib_IndirectTypeDescription const*>(desc.get())->pType);
            auto elem = mapTypeToJs(ctx, elemDesc.get()->pWeakRef);
            ValueRef val(ctx, unoTypeSequence(ctx, JS_NULL, 1, elem.ptr()));
            if (JS_IsException(val))
            {
                throw JsException();
            }
            return val;
        }
        case cpo::uno::TypeClass_ENUM:
        {
            auto rep = getUnoidlRepresentation(ctx, type.getTypeName());
            ValueRef val(ctx, unoTypeEnum(ctx, JS_NULL, 1, rep.ptr()));
            if (JS_IsException(val))
            {
                throw JsException();
            }
            return val;
        }
        case cpo::uno::TypeClass_STRUCT:
        {
            auto rep = getUnoidlRepresentation(ctx, type.getTypeName());
            ValueRef val(ctx, unoTypeStruct(ctx, JS_NULL, 1, rep.ptr()));
            if (JS_IsException(val))
            {
                throw JsException();
            }
            return val;
        }
        case cpo::uno::TypeClass_EXCEPTION:
        {
            auto rep = getUnoidlRepresentation(ctx, type.getTypeName());
            ValueRef val(ctx, unoTypeException(ctx, JS_NULL, 1, rep.ptr()));
            if (JS_IsException(val))
            {
                throw JsException();
            }
            return val;
        }
        case cpo::uno::TypeClass_INTERFACE:
        {
            auto rep = getUnoidlRepresentation(ctx, type.getTypeName());
            ValueRef val(ctx, unoTypeInterface(ctx, JS_NULL, 1, rep.ptr()));
            if (JS_IsException(val))
            {
                throw JsException();
            }
            return val;
        }
        default:
            O3TL_UNREACHABLE;
    }
}

ValueRef toJs(JSContext* ctx, cpo::uno::Type const& type, void const* value)
{
    switch (type.getTypeClass())
    {
        case cpo::uno::TypeClass_VOID:
            return ValueRef(ctx, JS_UNDEFINED);
        case cpo::uno::TypeClass_BOOLEAN:
            return ValueRef(ctx, JS_NewBool(ctx, *static_cast<bool const*>(value)));
        case cpo::uno::TypeClass_BYTE:
            return ValueRef(ctx, JS_NewInt32(ctx, *static_cast<sal_Int8 const*>(value)));
        case cpo::uno::TypeClass_SHORT:
            return ValueRef(ctx, JS_NewInt32(ctx, *static_cast<sal_Int16 const*>(value)));
        case cpo::uno::TypeClass_UNSIGNED_SHORT:
            return ValueRef(ctx, JS_NewInt32(ctx, *static_cast<sal_uInt16 const*>(value)));
        case cpo::uno::TypeClass_LONG:
            return ValueRef(ctx, JS_NewInt32(ctx, *static_cast<sal_Int32 const*>(value)));
        case cpo::uno::TypeClass_UNSIGNED_LONG:
            return ValueRef(ctx, JS_NewUint32(ctx, *static_cast<sal_uInt32 const*>(value)));
        case cpo::uno::TypeClass_HYPER:
            return ValueRef(ctx, JS_NewBigInt64(ctx, *static_cast<sal_Int64 const*>(value)));
        case cpo::uno::TypeClass_UNSIGNED_HYPER:
            return ValueRef(ctx, JS_NewBigUint64(ctx, *static_cast<sal_uInt64 const*>(value)));
        case cpo::uno::TypeClass_FLOAT:
            return ValueRef(ctx, JS_NewFloat64(ctx, *static_cast<float const*>(value)));
        case cpo::uno::TypeClass_DOUBLE:
            return ValueRef(ctx, JS_NewFloat64(ctx, *static_cast<double const*>(value)));
        case cpo::uno::TypeClass_CHAR:
        {
            auto const s = *static_cast<char16_t const*>(value);
            return ValueRef(ctx,
                            JS_NewStringUTF16(ctx, reinterpret_cast<std::uint16_t const*>(&s), 1));
        }
        case cpo::uno::TypeClass_STRING:
        {
            auto const& s = OUString::unacquired(static_cast<rtl_uString* const*>(value));
            return ValueRef(
                ctx, JS_NewStringUTF16(ctx, reinterpret_cast<std::uint16_t const*>(s.getStr()),
                                       s.getLength()));
        }
        case cpo::uno::TypeClass_TYPE:
            return mapTypeToJs(ctx, *static_cast<typelib_TypeDescriptionReference* const*>(value));
        case cpo::uno::TypeClass_ANY:
        {
            auto const any = static_cast<uno_Any const*>(value);
            return toJs(ctx, *reinterpret_cast<cpo::uno::Type const*>(&any->pType), any->pData);
        }
        case cpo::uno::TypeClass_SEQUENCE:
        {
            auto const seq = *static_cast<uno_Sequence* const*>(value);
            cpo::uno::TypeDescription desc(type);
            cpo::uno::TypeDescription elemDesc(
                reinterpret_cast<typelib_IndirectTypeDescription const*>(desc.get())->pType);
            std::vector<ValueRef> refs;
            for (sal_Int32 i = 0; i != seq->nElements; ++i)
            {
                refs.push_back(toJs(ctx, elemDesc.get()->pWeakRef,
                                    seq->elements + (i * elemDesc.get()->nSize)));
            }
            std::vector<JSValue> vals;
            for (auto& ref : refs)
            {
                vals.push_back(ref);
            }
            ValueRef arr(ctx, JS_NewArrayFrom(ctx, vals.size(), vals.data()));
            for (auto& ref : refs)
            {
                ref.release();
            }
            if (JS_IsException(arr))
            {
                throw JsException();
            }
            return arr;
        }
        case cpo::uno::TypeClass_ENUM:
        {
            auto const val = *static_cast<sal_Int32 const*>(value);
            cpo::uno::TypeDescription desc(type);
            auto const enumDesc = reinterpret_cast<typelib_EnumTypeDescription const*>(desc.get());
            sal_Int32 i = 0;
            for (; i != enumDesc->nEnumValues; ++i)
            {
                if (enumDesc->pEnumValues[i] == val)
                {
                    break;
                }
            }
            assert(i != enumDesc->nEnumValues); //TODO
            auto obj = getUnoidlRepresentation(
                ctx, Concat2View(type.getTypeName() + "."
                                 + OUString::unacquired(&enumDesc->ppEnumNames[i])));
            assert(JS_GetClassID(obj) == getRuntimeData(ctx)->enumeratorClassId); //TODO
            return obj;
        }
        case cpo::uno::TypeClass_STRUCT:
        case cpo::uno::TypeClass_EXCEPTION:
        {
            if (getOptionalType(type)) {
                cpo::uno::TypeDescription desc(type);
                auto const compDesc = reinterpret_cast<typelib_CompoundTypeDescription const*>(
                    desc.get());
                // Member 0 is IsPresent (boolean), member 1 is Value (T):
                auto const present = *reinterpret_cast<bool const *>(
                    static_cast<std::byte const *>(value) + compDesc->pMemberOffsets[0]);
                if (!present) {
                    return ValueRef(ctx, JS_NULL);
                }
                return toJs(
                    ctx, compDesc->ppTypeRefs[1],
                    static_cast<std::byte const *>(value) + compDesc->pMemberOffsets[1]);
            }
            ValueRef mems(ctx, JS_NewObject(ctx));
            if (JS_IsException(mems))
            {
                throw JsException();
            }
            cpo::uno::TypeDescription desc(type);
            auto compDesc = reinterpret_cast<typelib_CompoundTypeDescription const*>(desc.get());
            for (;;)
            {
                for (sal_Int32 i = 0; i != compDesc->nMembers; ++i)
                {
                    auto mem
                        = toJs(ctx, compDesc->ppTypeRefs[i],
                               static_cast<std::byte const*>(value) + compDesc->pMemberOffsets[i]);
                    if (JS_SetPropertyStr(
                            ctx, mems,
                            compoundMemberName(compDesc, i).getStr(),
                            mem.release())
                        == -1)
                    {
                        throw JsException();
                    }
                }
                compDesc = compDesc->pBaseTypeDescription;
                if (compDesc == nullptr)
                {
                    break;
                }
            }
            auto const id = type.getTypeName();
            auto n = id.indexOf('<');
            auto const rep = getUnoidlRepresentation(ctx, n == -1 ? id : id.subView(0, n));
            ValueRef val(ctx);
            if (n == -1)
            {
                val = JS_CallConstructor(ctx, rep, 1, mems.ptr());
                if (JS_IsException(val))
                {
                    throw JsException();
                }
            }
            else
            {
                ValueRef args(ctx, JS_NewArray(ctx));
                if (JS_IsException(args))
                {
                    throw JsException();
                }
                std::uint32_t arg = 0;
                assert(id.endsWith(">"));
                sal_Int32 nest = 0;
                ++n;
                cpo::uno::Reference<css::container::XHierarchicalNameAccess> mgr(
                    comphelper::getProcessComponentContext()->getValueByName(
                        u"/singletons/cpo.reflection.theTypeDescriptionManager"_ustr),
                    cpo::uno::UNO_QUERY_THROW);
                for (sal_Int32 i = n;; ++i)
                {
                    if (i == id.getLength() - 1 || (nest == 0 && id[i] == ','))
                    {
                        assert(nest == 0);
                        cpo::uno::Reference<cpo::reflection::XTypeDescription> td(
                            mgr->getByHierarchicalName(id.copy(n, i - n)),
                            cpo::uno::UNO_QUERY_THROW);
                        if (JS_SetPropertyUint32(
                                ctx, args, arg++,
                                mapTypeToJs(ctx, cpo::uno::Type(td->getTypeClass(), td->getName()))
                                    .release())
                            == -1)
                        {
                            throw JsException();
                        }
                        if (i == id.getLength() - 1)
                        {
                            break;
                        }
                        n = i + 1;
                    }
                    else if (id[i] == '<')
                    {
                        ++nest;
                    }
                    else if (id[i] == '>')
                    {
                        assert(nest != 0);
                        --nest;
                    }
                }
                JSValueConst argv[] = { args, mems };
                val = JS_CallConstructor(ctx, rep, 2, argv);
                if (JS_IsException(val))
                {
                    throw JsException();
                }
            }
            return val;
        }
        case cpo::uno::TypeClass_INTERFACE:
            return ValueRef(ctx,
                            wrapUnoObject(ctx, *static_cast<cpo::uno::XInterface* const*>(value)));
        default:
            O3TL_UNREACHABLE;
    }
}

ValueRef toJs(JSContext* ctx, cpo::uno::Any const& value)
{
    return toJs(ctx, value.getValueType(), value.getValue());
}

JSValue sameUnoObject(JSContext* ctx, JSValueConst, [[maybe_unused]] int argc, JSValueConst* argv)
{
    assert(argc >= 2);
    return callFromJs(ctx, [ctx, argv] {
        return JS_NewBool(
            ctx,
            *o3tl::forceAccess<cpo::uno::Reference<cpo::uno::XInterface>>(
                fromJsInterface(ctx, cppu::UnoType<cpo::uno::XInterface>::get(), argv[0]))
                == *o3tl::forceAccess<cpo::uno::Reference<cpo::uno::XInterface>>(
                       fromJsInterface(ctx, cppu::UnoType<cpo::uno::XInterface>::get(), argv[1])));
    });
}

// Live `$internal.createProxy` adapters indexed by id so `$internal.takeProxy` can return the
// same C++ adapter UNO was originally handed (each jsuno::execute uses a fresh JSRuntime, so
// JS-side identity does not survive):
std::mutex g_proxyMapMutex;
std::map<OUString, cpo::uno::Reference<cpo::uno::XInterface>> g_proxyMap;

// Per-callId rendezvous between ProxyInvocation::invoke (spinning Application::Yield) and
// jsuno::deliverProxyResult or jsuno::cancelProxyCall:
struct PendingProxyResult
{
    enum class State { Pending, Delivered, Cancelled };
    State state = State::Pending;
    std::string json;
};
std::mutex g_pendingProxyResultsMutex;
std::map<std::string, PendingProxyResult, std::less<>> g_pendingProxyResults;
sal_Int64 g_nextProxyCallId = 0;

// Return the declared return type of `methodName` on `interfaceType`, or void if it has no
// such method:
cpo::uno::Type lookupMethodReturnType(cpo::uno::Type const& interfaceType,
                                      std::u16string_view methodName)
{
    typelib_TypeDescription* td = nullptr;
    typelib_typedescriptionreference_getDescription(&td, interfaceType.getTypeLibType());
    if (td == nullptr)
    {
        return cppu::UnoType<void>::get();
    }
    typelib_typedescription_complete(&td);
    cpo::uno::Type ret = cppu::UnoType<void>::get();
    if (td->eTypeClass == typelib_TypeClass_INTERFACE)
    {
        auto const ifaceTd = reinterpret_cast<typelib_InterfaceTypeDescription*>(td);
        for (sal_Int32 i = 0; i != ifaceTd->nAllMembers; ++i)
        {
            typelib_TypeDescription* memberTd = nullptr;
            typelib_typedescriptionreference_getDescription(&memberTd, ifaceTd->ppAllMembers[i]);
            if (memberTd != nullptr)
            {
                if (memberTd->eTypeClass == typelib_TypeClass_INTERFACE_METHOD)
                {
                    auto const methodTd
                        = reinterpret_cast<typelib_InterfaceMethodTypeDescription*>(memberTd);
                    if (OUString::unacquired(&methodTd->aBase.pMemberName) == methodName)
                    {
                        ret = cpo::uno::Type(methodTd->pReturnTypeRef);
                        typelib_typedescription_release(memberTd);
                        break;
                    }
                }
                typelib_typedescription_release(memberTd);
            }
        }
    }
    typelib_typedescription_release(td);
    return ret;
}

class ProxyInvocation final : public cppu::WeakImplHelper<css::script::XInvocation>
{
public:
    ProxyInvocation(cpo::uno::Type interfaceType, OUString proxyId,
                    std::function<bool(std::string_view payload)> proxyCallHook)
        : m_interfaceType(std::move(interfaceType))
        , m_proxyId(std::move(proxyId))
        , m_proxyCallHook(std::move(proxyCallHook))
    {
    }

    cpo::uno::Reference<css::beans::XIntrospectionAccess> getIntrospection() override
    {
        return {};
    }

    cpo::uno::Any invoke(OUString const& aFunctionName,
                                  cpo::uno::Sequence<cpo::uno::Any> const& aParams,
                                  cpo::uno::Sequence<sal_Int16>& aOutParamIndex,
                                  cpo::uno::Sequence<cpo::uno::Any>& aOutParam) override
    {
        aOutParamIndex = {};
        aOutParam = {};

        if (aFunctionName == u"getTypes") {
            return cpo::uno::Any(
                cpo::uno::Sequence{
                    cppu::UnoType<css::lang::XTypeProvider>::get(), m_interfaceType});
        }
        if (aFunctionName == u"getImplementationId") {
            return cpo::uno::Any(cpo::uno::Sequence<sal_Int8>{});
        }

        cpo::uno::Type const returnType = lookupMethodReturnType(m_interfaceType, aFunctionName);
        bool const isVoid = returnType.getTypeClass() == cpo::uno::TypeClass_VOID;
        // Void-return methods are fire-and-forget; non-void methods spin Application::Yield
        // below until the iframe answers (listener notifications often fire from engine code
        // that cannot tolerate Application::Yield re-entry, and a void handler's only signal
        // back to its caller would be an exception --- which no listener we mirror does):
        std::string callId;
        if (!isVoid)
        {
            std::lock_guard lock(g_pendingProxyResultsMutex);
            callId = "c" + std::to_string(g_nextProxyCallId++);
            g_pendingProxyResults[callId] = {};
        }

        OString payload;
        {
            tools::JsonWriter w;
            try
            {
                w.put("proxyId", m_proxyId);
                if (!callId.empty())
                {
                    w.put("callId", callId);
                }
                w.put("method", aFunctionName);
                {
                    auto const args = w.startArray("args");
                    for (auto const& a : aParams)
                    {
                        OStringBuffer buf;
                        comphelper::appendUnoAsJson(buf, a.getValueType(), a.getValue());
                        w.putRaw(buf);
                    }
                }
            }
            catch (...)
            {
                // Finalise the JsonWriter so its destructor doesn't assert on an unfinished
                // write while we propagate the real exception:
                (void)w.finishAndGetAsOString();
                throw;
            }
            payload = w.finishAndGetAsOString();
        }
        if (m_proxyCallHook)
        {
            if (!m_proxyCallHook(payload)) {
                if (isVoid) {
                    return {};
                }
                {
                    std::lock_guard lock(g_pendingProxyResultsMutex);
                    g_pendingProxyResults.erase(callId);
                }
                throw css::lang::DisposedException(
                    "proxy call " + OUString::fromUtf8(callId) + " not made, as its session ended");
            }
        }

        if (isVoid)
        {
            return {};
        }

        // Spin Application::Yield until the iframe delivers a value for our callId, holding
        // the SolarMutex Yield needs (the listener convention releases it around our
        // invocation, and Yield drops it during waits so the wire-side dispatch can still
        // grab it) and bracketing the spin with push/popExpectedReentry so the host poll
        // loop's non-async-dialog guard does not flag the intentional kitPoll re-entry:
        SolarMutexGuard guard;
        vcl::kit::pushExpectedReentry();
        struct ReentryPopper
        {
            ~ReentryPopper() { vcl::kit::popExpectedReentry(); }
        } popper;
        // Other sessions' input handled during the spin switches to their views, so switch back to
        // the view that was current when the call was made:
        comphelper::ScopeGuard restoreView(
            [view = KitHelper::getCurrentView()] { KitHelper::setView(view); });
        std::string jsonResult;
        auto state = PendingProxyResult::State::Pending;
        for (;;)
        {
            {
                std::lock_guard lock(g_pendingProxyResultsMutex);
                auto const it = g_pendingProxyResults.find(callId);
                if (it != g_pendingProxyResults.end()
                    && it->second.state != PendingProxyResult::State::Pending)
                {
                    jsonResult = std::move(it->second.json);
                    state = it->second.state;
                    g_pendingProxyResults.erase(it);
                    break;
                }
            }
            Application::Yield();
        }
        if (state == PendingProxyResult::State::Cancelled) {
            throw css::lang::DisposedException(
                "proxy call " + OUString::fromUtf8(callId) + " cancelled, as its session ended");
        }
        return comphelper::parseJsonToAny(OUString::fromUtf8(jsonResult), returnType);
    }

    void setValue(OUString const&, cpo::uno::Any const&) override {}

    cpo::uno::Any getValue(OUString const&) override { return {}; }

    bool hasMethod(OUString const&) override { return true; }

    bool hasProperty(OUString const&) override { return false; }

private:
    cpo::uno::Type m_interfaceType;
    OUString m_proxyId;
    std::function<bool(std::string_view payload)> m_proxyCallHook;
};

JSValue internalCreateProxy(JSContext* ctx, JSValueConst, [[maybe_unused]] int argc, JSValueConst* argv)
{
    assert(argc >= 2);
    return callFromJs(ctx, [ctx, argv] {
        if (JS_GetClassID(argv[0]) != getRuntimeData(ctx)->interfaceClassId)
        {
            JS_ThrowTypeError(ctx,
                              "$internal.createProxy: first argument must be a UNO interface type");
            throw JsException();
        }
        cpo::uno::Type const interfaceType(static_cast<typelib_TypeDescriptionReference*>(
            JS_GetOpaque(argv[0], getRuntimeData(ctx)->interfaceClassId)));
        if (!JS_IsString(argv[1]))
        {
            JS_ThrowTypeError(ctx, "$internal.createProxy: second argument must be a string id");
            throw JsException();
        }
        std::size_t idLen = 0;
        UniqueCString16 const idStr(ctx, JS_ToCStringLenUTF16(ctx, &idLen, argv[1]));
        if (idStr.get() == nullptr)
        {
            throw JsException();
        }
        OUString const id(idStr.get(), idLen);
        cpo::uno::Reference<css::script::XInvocation> invocation(
            new ProxyInvocation(interfaceType, id, getRuntimeData(ctx)->proxyCallHook));
        cpo::uno::Reference<css::script::XInvocationAdapterFactory> factory
            = css::script::InvocationAdapterFactory::create(
                comphelper::getProcessComponentContext());
        //TODO: Ideally, XInvocationAdapterFactory::createAdapter would automatically add
        // XTypeProvider support:
        cpo::uno::Reference<cpo::uno::XInterface> adapter(
            factory->createAdapter(
                invocation, { cppu::UnoType<css::lang::XTypeProvider>::get(), interfaceType }),
            cpo::uno::UNO_SET_THROW);
        {
            std::lock_guard lock(g_proxyMapMutex);
            auto const[it, inserted] = g_proxyMap.try_emplace(id, adapter);
            if (!inserted)
            {
                JS_ThrowReferenceError(ctx, "$internal.createProxy: id is already in use");
                throw JsException();
            }
        }
        return wrapUnoObject(ctx, adapter);
    });
}

JSValue internalTakeProxy(JSContext* ctx, JSValueConst, [[maybe_unused]] int argc, JSValueConst* argv)
{
    assert(argc >= 1);
    return callFromJs(ctx, [ctx, argv] {
        if (!JS_IsString(argv[0]))
        {
            JS_ThrowTypeError(ctx, "$internal.takeProxy: argument must be a string id");
            throw JsException();
        }
        std::size_t idLen = 0;
        UniqueCString16 const idStr(ctx, JS_ToCStringLenUTF16(ctx, &idLen, argv[0]));
        if (idStr.get() == nullptr)
        {
            throw JsException();
        }
        OUString const id(idStr.get(), idLen);
        cpo::uno::Reference<cpo::uno::XInterface> adapter;
        {
            std::lock_guard lock(g_proxyMapMutex);
            auto const it = g_proxyMap.find(id);
            if (it == g_proxyMap.end())
            {
                JS_ThrowReferenceError(ctx, "$internal.takeProxy: no proxy with that id");
                throw JsException();
            }
            adapter = std::move(it->second);
            g_proxyMap.erase(it);
        }
        return wrapUnoObject(ctx, adapter);
    });
}

JSValue internalEvalWithSource(JSContext * ctx, JSValueConst, int argc, JSValueConst* argv) {
    return callFromJs(ctx, [ctx, argc, argv] {
        if (argc != 3 || !JS_IsString(argv[0]) || !JS_IsString(argv[1]) || !JS_IsNumber(argv[2])) {
            JS_ThrowTypeError(ctx, "$internal.evalWithSource: (script, source, line) required");
            throw JsException();
        }
        std::size_t scriptLen = 0;
        UniqueCString8 const script(ctx, JS_ToCStringLen(ctx, &scriptLen, argv[0]));
        if (script.get() == nullptr) {
            throw JsException();
        }
        UniqueCString8 const source(ctx, JS_ToCString(ctx, argv[1]));
        if (source.get() == nullptr) {
            throw JsException();
        }
        int32_t line = 1;
        JS_ToInt32(ctx, &line, argv[2]);
        JSEvalOptions opts{JS_EVAL_OPTIONS_VERSION, JS_EVAL_TYPE_GLOBAL, source.get(), line};
        return JS_Eval2(ctx, script.get(), scriptLen, &opts);
    });
}

JSValue internalRegister(JSContext * ctx, JSValueConst, int argc, JSValueConst * argv) {
    return callFromJs(ctx, [ctx, argc, argv] {
        if (argc != 3 || !JS_IsString(argv[0]) || !JS_IsString(argv[1])) {
            JS_ThrowTypeError(ctx, "$internal.register: (kind, extensionId, options) required");
            throw JsException();
        }
        UniqueCString8 const kind(ctx, JS_ToCString(ctx, argv[0]));
        if (kind.get() == nullptr) {
            throw JsException();
        }
        UniqueCString8 const extensionId(ctx, JS_ToCString(ctx, argv[1]));
        if (extensionId.get() == nullptr) {
            throw JsException();
        }
        ValueRef const json(ctx, JS_JSONStringify(ctx, argv[2], JS_UNDEFINED, JS_UNDEFINED));
        if (JS_IsException(json)) {
            throw JsException();
        }
        if (JS_IsUndefined(json)) {
            JS_ThrowTypeError(ctx, "$internal.register: the options must be a JSON value");
            throw JsException();
        }
        std::size_t length;
        UniqueCString8 const options(ctx, JS_ToCStringLen(ctx, &length, json));
        if (options.get() == nullptr) {
            throw JsException();
        }
        getRuntimeData(ctx)->registrations.push_back(
            { kind.get(), extensionId.get(), std::string(options.get(), length) });
        return JS_UNDEFINED;
    });
}

JSValue internalSuppressLegacyUnoApiStart(JSContext* ctx, JSValueConst, int, JSValueConst*)
{
    return callFromJs(ctx, [ctx] {
        getRuntimeData(ctx)->legacyApiWarningSuppressions.push_back(
            comphelper::suppressLegacyApiWarning());
        return JS_UNDEFINED;
    });
}

JSValue internalSuppressLegacyUnoApiEnd(JSContext* ctx, JSValueConst, int, JSValueConst*)
{
    auto& suppressions = getRuntimeData(ctx)->legacyApiWarningSuppressions;
    if (suppressions.empty())
    {
        SAL_INFO("jsuno", "spurious $internal.suppressLegacyUnoApiEnd() call");
        return JS_UNDEFINED;
    }
    suppressions.pop_back();
    return JS_UNDEFINED;
}

JSValue invokeUno(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int,
                  JSValueConst* func_data)
{
    return callFromJs(ctx, [ctx, this_val, argc, argv, func_data] {
        auto const info = static_cast<css::script::InvocationInfo const*>(
            JS_GetOpaque(func_data[0], getRuntimeData(ctx)->pointerClassId));
        if (argc != info->aParamTypes.getLength())
        {
            JS_ThrowSyntaxError(ctx, "TODO: BAD NUMBER OF ARGUMENTS");
            throw JsException();
        }
        cpo::uno::Sequence<cpo::uno::Any> args(info->aParamTypes.getLength());
        for (int i = 0; i != argc; ++i)
        {
            if (info->aParamModes[i] == cpo::reflection::ParamMode_OUT)
            {
                continue;
            }
            ValueRef arg(ctx);
            if (info->aParamModes[i] == cpo::reflection::ParamMode_IN)
            {
                arg = JS_DupValue(ctx, argv[i]);
            }
            else
            {
                AtomRef const a(ctx, JS_NewAtom(ctx, "val"));
                assert(a != JS_ATOM_NULL); //TODO
                auto const has = JS_HasProperty(ctx, argv[i], a);
                if (has == -1)
                {
                    throw JsException();
                }
                if (has == 0)
                {
                    JS_ThrowTypeError(ctx, "TODO: BAD INOUT ARG");
                    throw JsException();
                }
                arg = JS_GetProperty(ctx, argv[i], a);
                if (JS_IsException(arg))
                {
                    throw JsException();
                }
            }
            args.getArray()[i] = fromJs(ctx, info->aParamTypes[i], arg);
        }
        cpo::uno::Sequence<sal_Int16> outParamIndex; //TODO
        cpo::uno::Sequence<cpo::uno::Any> outParam;
        ValueRef ret(ctx);
        try
        {
            ret = toJs(
                ctx,
                cpo::uno::Reference<css::script::XInvocation>(
                    css::script::Invocation::create(comphelper::getProcessComponentContext())
                        ->createInstanceWithArguments(
                            { cpo::uno::Any(cpo::uno::Reference(static_cast<cpo::uno::XInterface*>(
                                JS_GetOpaque(this_val, getRuntimeData(ctx)->wrapperClassId)))) }),
                    cpo::uno::UNO_QUERY_THROW)
                    ->invoke(info->aName, args, outParamIndex, outParam));
        }
        catch (cpo::reflection::InvocationTargetException e)
        {
            cppu::throwException(e.TargetException);
        }
        assert(outParamIndex.getLength() == outParam.getLength());
        for (sal_Int32 i = 0; i != outParamIndex.getLength(); ++i)
        {
            auto out = toJs(ctx, outParam[i]);
            if (JS_SetPropertyStr(ctx, argv[outParamIndex[i]], "val", out.release()) == -1)
            {
                throw JsException();
            }
        }
        return ret.release();
    });
}

ValueRef eval(JSContext * ctx, std::string_view script, char const * source, int line) {
    assert(!script.empty() && script.back() == '\0');
    JSEvalOptions opts{JS_EVAL_OPTIONS_VERSION, JS_EVAL_TYPE_GLOBAL, source, line};
    return ValueRef(ctx, JS_Eval2(ctx, script.data(), script.size() - 1, &opts));
}

// Call the function with the elements of the JSON array in arguments (whose last element must be a
// terminating NUL) as its arguments:
ValueRef callWithArguments(JSContext * ctx, JSValueConst function, std::string_view arguments) {
    assert(!arguments.empty() && arguments.back() == '\0');
    if (!JS_IsFunction(ctx, function)) {
        return ValueRef(ctx, JS_ThrowTypeError(ctx, "the script is not a function"));
    }
    ValueRef const array(
        ctx, JS_ParseJSON(ctx, arguments.data(), arguments.size() - 1, "<arguments>"));
    if (JS_IsException(array)) {
        return ValueRef(ctx, JS_EXCEPTION);
    }
    if (!JS_IsArray(array)) {
        return ValueRef(ctx, JS_ThrowTypeError(ctx, "the arguments are not an array"));
    }
    int64_t length;
    if (JS_GetLength(ctx, array, &length) == -1) {
        return ValueRef(ctx, JS_EXCEPTION);
    }
    std::vector<ValueRef> elements;
    std::vector<JSValue> argv;
    for (int64_t i = 0; i != length; ++i) {
        elements.emplace_back(ctx, JS_GetPropertyInt64(ctx, array, i));
        if (JS_IsException(elements.back())) {
            return ValueRef(ctx, JS_EXCEPTION);
        }
        argv.push_back(elements.back());
    }
    return ValueRef(ctx, JS_Call(ctx, function, JS_UNDEFINED, argv.size(), argv.data()));
}

// Parse err.stack (QuickJS format) into structured frames.  Each frame appears on its own
// line, typically "    at NAME (SOURCE:LINE:COL)".  Non-matching lines (e.g. a synthesized
// "Error\n" preamble, or "at <anonymous> (native)" frames without a source location) are
// skipped rather than pushed as partial frames.
void parseStackTrace(
    JSContext * ctx, ValueRef const & err, std::vector<jsuno::Exception::Frame> & stack)
{
    ValueRef const stackVal(ctx, JS_GetPropertyStr(ctx, err, "stack"));
    if (!JS_IsString(stackVal)) {
        return;
    }
    auto const p = toWellFormedUtf8(ctx, stackVal);
    if (!p) {
        return;
    }
    static const std::regex reFrame(R"(at\s+([^\n]+?)\s*\(([^)]+?):(\d+):(\d+)\))");
    auto const end = std::cregex_iterator();
    for (auto i = std::cregex_iterator(p->getStr(), p->getStr() + p->getLength(), reFrame);
         i != end; ++i)
    {
        stack.emplace_back((*i)[2].str(), (*i)[3].str(), (*i)[4].str(), (*i)[1].str());
    }
    // Drop a QuickJS synthetic <eval> frame at the bottom of the stack:
    if (stack.size() >= 2 && stack.back().functionName == "<eval>") {
        stack.pop_back();
    }
}

jsuno::Exception extractException(JSContext* ctx, ValueRef const& err)
{
    jsuno::Exception exc;
    bool haveMessage = false;
    if (JS_IsObject(err))
    {
        ValueRef const nameVal(ctx, JS_GetPropertyStr(ctx, err, "name"));
        if (JS_IsString(nameVal))
        {
            if (auto const p = toWellFormedUtf8(ctx, nameVal))
            {
                exc.name.assign(p->getStr(), p->getLength());
            }
        }
        if (exc.name.empty()) {
            // For a UNO exception marshaled to JS, extract its name from the constructor's opaque
            // 'data member:
            if (ValueRef const ctorVal(ctx, JS_GetPropertyStr(ctx, err, "constructor"));
                JS_IsObject(ctorVal))
            {
                if (ValueRef const dataVal(ctx, JS_GetPropertyStr(ctx, ctorVal, "'data"));
                    JS_IsObject(dataVal))
                {
                    auto const typeRef = static_cast<typelib_TypeDescriptionReference *>(
                        JS_GetOpaque(dataVal, getRuntimeData(ctx)->exceptionClassId));
                    if (typeRef != nullptr) {
                        exc.name = OUString::unacquired(&typeRef->pTypeName).toUtf8();
                        if (ValueRef const originVal(ctx, JS_GetPropertyStr(ctx, err, "Origin"));
                            JS_IsString(originVal))
                        {
                            if (auto const p = toWellFormedUtf8(ctx, originVal)) {
                                exc.name.append(" at ").append(p->getStr(), p->getLength());
                            }
                        }
                    }
                }
            }
        }
        ValueRef const msgVal(ctx, JS_GetPropertyStr(ctx, err, "message"));
        if (JS_IsString(msgVal))
        {
            if (auto const p = toWellFormedUtf8(ctx, msgVal))
            {
                exc.message.assign(p->getStr(), p->getLength());
                haveMessage = true;
            }
        }
        parseStackTrace(ctx, err, exc.stack);
    }
    if (!haveMessage)
    {
        ValueRef const str(ctx, JS_ToString(ctx, err));
        if (!JS_IsException(str))
        {
            if (auto const p = toWellFormedUtf8(ctx, str))
            {
                exc.message.assign(p->getStr(), p->getLength());
            }
        }
    }
    return exc;
}

// The stack that a script may use on the current thread, which is at most 4 MiB, and leaves 256
// KiB of the thread's stack (where its size is known) for the native code that the script calls:
std::size_t maxStackSize() {
    std::size_t const max = 4 * 1024 * 1024;
    std::size_t const reserve = 256 * 1024;
    char here;
    auto const top = reinterpret_cast<std::uintptr_t>(&here);
    std::uintptr_t bottom = 0;
#if defined __linux__
    pthread_attr_t attr;
    if (pthread_getattr_np(pthread_self(), &attr) == 0) {
        void * address;
        std::size_t size;
        if (pthread_attr_getstack(&attr, &address, &size) == 0) {
            bottom = reinterpret_cast<std::uintptr_t>(address);
        }
        pthread_attr_destroy(&attr);
    }
#elif defined __APPLE__
    bottom = reinterpret_cast<std::uintptr_t>(pthread_get_stackaddr_np(pthread_self()))
        - pthread_get_stacksize_np(pthread_self());
#elif defined _WIN32
    ULONG_PTR low;
    ULONG_PTR high;
    GetCurrentThreadStackLimits(&low, &high);
    bottom = low;
#endif
    if (bottom == 0 || bottom >= top) {
        return max;
    }
    // The limit is at least one byte (as QuickJS takes a size of zero as no limit, and one byte
    // makes every call of a JS function fail):
    return std::clamp<std::size_t>(top - bottom, reserve + 1, reserve + max) - reserve;
}

int interruptAtDeadline(JSContext *, void * opaque) {
    return std::chrono::steady_clock::now()
            >= *static_cast<std::chrono::steady_clock::time_point const *>(opaque)
        ? 1 : 0;
}

}

jsuno::Exception::~Exception() = default;

jsuno::Result jsuno::execute(
    std::u8string_view prelude, std::string_view script, std::string_view source, int line,
    std::string_view arguments,
    std::function<void(std::string_view level, std::string_view message)> consoleHook,
    std::function<bool(std::string_view payload)> proxyCallHook,
    std::chrono::steady_clock::duration timeLimit, std::size_t memoryLimit)
{
    auto const rt = JS_NewRuntime();
    JS_SetMaxStackSize(rt, maxStackSize());
    if (memoryLimit != 0) {
        JS_SetMemoryLimit(rt, memoryLimit);
    }
    auto const deadline = std::chrono::steady_clock::now() + timeLimit;
    if (timeLimit != std::chrono::steady_clock::duration::zero()) {
        JS_SetInterruptHandler(
            rt, interruptAtDeadline,
            const_cast<std::chrono::steady_clock::time_point *>(&deadline));
    }
    JS_SetRuntimeOpaque(
        rt, new RuntimeData(rt, source, line, std::move(consoleHook), std::move(proxyCallHook)));
    JS_NewClassID(rt, &getRuntimeData(rt)->pointerClassId);
    JSClassDef pointerClass{ "InternalPointer", pointerFinalizer, nullptr, nullptr, nullptr };
    [[maybe_unused]] auto e = JS_NewClass(rt, getRuntimeData(rt)->pointerClassId, &pointerClass);
    assert(e == 0); //TODO
    JS_NewClassID(rt, &getRuntimeData(rt)->wrapperClassId);
    JSClassExoticMethods wrapperMethods{
        wrapperGetOwnProperty, nullptr /*TODO*/, nullptr, nullptr, nullptr, nullptr,
        wrapperSetProperty
    };
    JSClassDef wrapperClass{ "UnoWrapper", wrapperFinalizer, nullptr, nullptr, &wrapperMethods };
    e = JS_NewClass(rt, getRuntimeData(rt)->wrapperClassId, &wrapperClass);
    assert(e == 0); //TODO
    JS_NewClassID(rt, &getRuntimeData(rt)->enumeratorClassId);
    JSClassDef enumeratorClass("UnoidlEnumerator", enumeratorFinalizer, nullptr, nullptr, nullptr);
    e = JS_NewClass(rt, getRuntimeData(rt)->enumeratorClassId, &enumeratorClass);
    assert(e == 0); //TODO
    JS_NewClassID(rt, &getRuntimeData(rt)->compoundClassId);
    JSClassDef compoundClass("UnoStruct", compoundFinalizer, nullptr, nullptr, nullptr);
    e = JS_NewClass(rt, getRuntimeData(rt)->compoundClassId, &compoundClass);
    assert(e == 0); //TODO
    JS_NewClassID(rt, &getRuntimeData(rt)->typeClassId);
    JSClassDef typeClass("UnoType", typeFinalizer, nullptr, nullptr, nullptr);
    e = JS_NewClass(rt, getRuntimeData(rt)->typeClassId, &typeClass);
    assert(e == 0); //TODO
    JS_NewClassID(rt, &getRuntimeData(rt)->enumClassId);
    JSClassDef enumClass("UnoidlEnumType", enumFinalizer, nullptr, nullptr, nullptr);
    e = JS_NewClass(rt, getRuntimeData(rt)->enumClassId, &enumClass);
    assert(e == 0); //TODO
    JS_NewClassID(rt, &getRuntimeData(rt)->structClassId);
    JSClassDef structClass("UnoidlStructType", structFinalizer, nullptr, nullptr, nullptr);
    e = JS_NewClass(rt, getRuntimeData(rt)->structClassId, &structClass);
    assert(e == 0); //TODO
    JS_NewClassID(rt, &getRuntimeData(rt)->exceptionClassId);
    JSClassDef exceptionClass("UnoidlExceptionType", exceptionFinalizer, nullptr, nullptr, nullptr);
    e = JS_NewClass(rt, getRuntimeData(rt)->exceptionClassId, &exceptionClass);
    assert(e == 0); //TODO
    JS_NewClassID(rt, &getRuntimeData(rt)->interfaceClassId);
    JSClassDef interfaceClass("UnoidlInterfaceType", interfaceFinalizer, nullptr, nullptr, nullptr);
    e = JS_NewClass(rt, getRuntimeData(rt)->interfaceClassId, &interfaceClass);
    assert(e == 0); //TODO
    JS_NewClassID(rt, &getRuntimeData(rt)->ctorClassId);
    JSClassDef ctorClass("UnoidlSingleton", ctorFinalizer, nullptr, nullptr, nullptr);
    e = JS_NewClass(rt, getRuntimeData(rt)->ctorClassId, &ctorClass);
    assert(e == 0); //TODO
    JS_NewClassID(rt, &getRuntimeData(rt)->singletonClassId);
    JSClassDef singletonClass("UnoidlSingleton", singletonFinalizer, nullptr, nullptr, nullptr);
    e = JS_NewClass(rt, getRuntimeData(rt)->singletonClassId, &singletonClass);
    assert(e == 0); //TODO
    JS_NewClassID(rt, &getRuntimeData(rt)->moduleClassId);
    JSClassExoticMethods moduleMethods{ nullptr, nullptr /*TODO*/,  nullptr, nullptr,
                                        nullptr, moduleGetProperty, nullptr };
    JSClassDef moduleClass("UnoidlModule", moduleFinalizer, nullptr, nullptr, &moduleMethods);
    e = JS_NewClass(rt, getRuntimeData(rt)->moduleClassId, &moduleClass);
    assert(e == 0); //TODO
    auto const ctx = JS_NewContext(rt);
    {
        static JSCFunctionListEntry const functions[] = {
            JS_CFUNC_DEF("toString", 0, typeToString),
        };
        ValueRef proto(ctx, JS_NewObject(ctx));
        JS_SetPropertyFunctionList(ctx, proto, functions, std::size(functions));
        JS_SetClassProto(ctx, getRuntimeData(ctx)->typeClassId, proto.release());
    }
    {
        static JSCFunctionListEntry const functions[] = {
            JS_CFUNC_DEF("toJSON", 0, enumeratorToString),
            JS_CFUNC_DEF("toString", 0, enumeratorToString),
        };
        ValueRef proto(ctx, JS_NewObject(ctx));
        JS_SetPropertyFunctionList(ctx, proto, functions, std::size(functions));
        JS_SetClassProto(ctx, getRuntimeData(ctx)->enumeratorClassId, proto.release());
    }
    {
        static JSCFunctionListEntry const functions[] = {
            JS_CFUNC_DEF("toString", 0, wrapperToString),
        };
        ValueRef proto(ctx, JS_NewObject(ctx));
        JS_SetPropertyFunctionList(ctx, proto, functions, std::size(functions));
        JS_SetClassProto(ctx, getRuntimeData(ctx)->wrapperClassId, proto.release());
    }
    std::optional<jsuno::Exception> exc;
    std::string result;
    {
        ValueRef const global(ctx, JS_GetGlobalObject(ctx));
        getRuntimeData(ctx)->symbolIteratorAtom = JS_ValueToAtom(
            ctx, ValueRef(ctx, JS_GetPropertyStr(
                                   ctx, ValueRef(ctx, JS_GetPropertyStr(ctx, global, "Symbol")),
                                   "iterator")));
        ValueRef console(ctx, JS_NewObject(ctx));
        JS_SetPropertyStr(ctx, console, "assert", JS_NewCFunction(ctx, consoleAssert, "assert", 0));
        JS_SetPropertyStr(ctx, console, "debug", JS_NewCFunction(ctx, consoleDebug, "debug", 0));
        JS_SetPropertyStr(ctx, console, "error", JS_NewCFunction(ctx, consoleError, "error", 0));
        JS_SetPropertyStr(ctx, console, "info", JS_NewCFunction(ctx, consoleInfo, "info", 0));
        JS_SetPropertyStr(ctx, console, "log", JS_NewCFunction(ctx, consoleLog, "log", 0));
        JS_SetPropertyStr(ctx, console, "trace", JS_NewCFunction(ctx, consoleTrace, "trace", 0));
        JS_SetPropertyStr(ctx, console, "warn", JS_NewCFunction(ctx, consoleWarn, "warn", 0));
        JS_SetPropertyStr(ctx, global, "console", console.release());
        ValueRef uno(ctx, JS_NewObject(ctx));
        ValueRef type(ctx, JS_NewObject(ctx));
        setTypeProperty(ctx, type, "void", cppu::UnoType<void>::get());
        setTypeProperty(ctx, type, "boolean", cppu::UnoType<bool>::get());
        setTypeProperty(ctx, type, "byte", cppu::UnoType<sal_Int8>::get());
        setTypeProperty(ctx, type, "short", cppu::UnoType<sal_Int16>::get());
        setTypeProperty(ctx, type, "unsigned_short", cppu::UnoType<sal_uInt16>::get());
        setTypeProperty(ctx, type, "long", cppu::UnoType<sal_Int32>::get());
        setTypeProperty(ctx, type, "unsigned_long", cppu::UnoType<sal_uInt32>::get());
        setTypeProperty(ctx, type, "hyper", cppu::UnoType<sal_Int64>::get());
        setTypeProperty(ctx, type, "unsigned_hyper", cppu::UnoType<sal_uInt64>::get());
        setTypeProperty(ctx, type, "float", cppu::UnoType<float>::get());
        setTypeProperty(ctx, type, "double", cppu::UnoType<double>::get());
        setTypeProperty(ctx, type, "char", cppu::UnoType<char16_t>::get());
        setTypeProperty(ctx, type, "string", cppu::UnoType<OUString>::get());
        setTypeProperty(ctx, type, "type", cppu::UnoType<cpo::uno::Type>::get());
        setTypeProperty(ctx, type, "any", cppu::UnoType<cpo::uno::Any>::get());
        JS_SetPropertyStr(ctx, type, "sequence",
                          JS_NewCFunction(ctx, unoTypeSequence, "sequence", 1));
        JS_SetPropertyStr(ctx, type, "enum", JS_NewCFunction(ctx, unoTypeEnum, "enum", 1));
        JS_SetPropertyStr(ctx, type, "struct", JS_NewCFunction(ctx, unoTypeStruct, "struct", 1));
        JS_SetPropertyStr(ctx, type, "exception",
                          JS_NewCFunction(ctx, unoTypeException, "exception", 1));
        JS_SetPropertyStr(ctx, type, "interface",
                          JS_NewCFunction(ctx, unoTypeInterface, "interface", 1));
        JS_SetPropertyStr(ctx, uno, "type", type.release());
        ValueRef idl(ctx, JS_NewObjectClass(ctx, getRuntimeData(ctx)->moduleClassId));
        e = JS_SetOpaque(idl, stringAcquire(u""_ustr));
#if defined DBG_UTIL
        getRuntimeData(ctx)->toFinalize.inc();
#endif
        assert(e == 0); //TODO
        JS_SetPropertyStr(ctx, uno, "idl", idl.release());
        ValueRef anyProto(ctx, JS_NewObject(ctx));
        assert(!JS_IsException(anyProto)); //TODO
        ValueRef anyCtor(ctx, JS_NewCFunction2(ctx, unoAny, "Any", 1, JS_CFUNC_constructor, 0));
        assert(!JS_IsException(anyCtor)); //TODO
        JS_SetConstructor(ctx, anyCtor, anyProto);
        JS_SetPropertyStr(ctx, uno, "Any", anyCtor.release());
        JS_SetPropertyStr(ctx, uno, "sameUnoObject",
                          JS_NewCFunction(ctx, sameUnoObject, "sameUnoObject", 2));
        JS_SetPropertyStr(ctx, uno, "componentContext",
                          wrapUnoObject(ctx, comphelper::getProcessComponentContext()));
        JS_SetPropertyStr(ctx, global, "uno", uno.release());
        // Plumbing for cool.js's attach/detach trampolines; not part of the JS UNO surface
        // proper:
        ValueRef internalObj(ctx, JS_NewObject(ctx));
        JS_SetPropertyStr(ctx, internalObj, "createProxy",
                          JS_NewCFunction(ctx, internalCreateProxy, "createProxy", 2));
        JS_SetPropertyStr(ctx, internalObj, "takeProxy",
                          JS_NewCFunction(ctx, internalTakeProxy, "takeProxy", 1));
        JS_SetPropertyStr(
            ctx, internalObj, "evalWithSource",
            JS_NewCFunction(ctx, internalEvalWithSource, "evalWithSource", 3));
        JS_SetPropertyStr(
            ctx, internalObj, "register", JS_NewCFunction(ctx, internalRegister, "register", 3));
        JS_SetPropertyStr(ctx, internalObj, "suppressLegacyUnoApiStart",
                          JS_NewCFunction(ctx, internalSuppressLegacyUnoApiStart,
                                          "suppressLegacyUnoApiStart", 0));
        JS_SetPropertyStr(
            ctx, internalObj, "suppressLegacyUnoApiEnd",
            JS_NewCFunction(ctx, internalSuppressLegacyUnoApiEnd, "suppressLegacyUnoApiEnd", 0));
        JS_SetPropertyStr(ctx, global, "$internal", internalObj.release());
        JS_SetPropertyStr(
            ctx, global, "cool",
            wrapUnoObject(ctx, cool::get(comphelper::getProcessComponentContext())));
        ValueRef evalRes(eval(
            ctx, std::string_view(reinterpret_cast<char const *>(prelude.data()), prelude.size()),
            "<prelude>", 1));
        if (!JS_IsException(evalRes)) {
            evalRes = eval(ctx, script, getRuntimeData(ctx)->source.c_str(), line);
        }
        if (!JS_IsException(evalRes)) {
            evalRes = callWithArguments(ctx, evalRes, arguments);
        }
        if (JS_IsException(evalRes))
        {
            //TODO: reconstruct UNO exceptions
            ValueRef const err(ctx, JS_GetException(ctx));
            assert(!JS_IsException(err)); //TODO?
            exc = extractException(ctx, err);
        }
        else
        {
            ValueRef const json(ctx, JS_JSONStringify(ctx, evalRes, JS_UNDEFINED, JS_UNDEFINED));
            if (JS_IsException(json))
            {
                // JSON.stringify itself can throw, e.g. on BigInt values or circular references:
                ValueRef const err(ctx, JS_GetException(ctx));
                assert(!JS_IsException(err)); //TODO?
                exc = extractException(ctx, err);
            }
            else if (!JS_IsUndefined(json))
            {
                // Values that JSON.stringify drops (undefined, functions, symbols) come back as
                // JS_UNDEFINED, for which we use an empty string:
                std::size_t n;
                UniqueCString8 const p(ctx, JS_ToCStringLen(ctx, &n, json));
                if (p.get() != nullptr)
                {
                    result.assign(p.get(), n);
                }
            }
        }
    }
    JS_FreeContext(ctx);
    std::unique_ptr<RuntimeData> data(getRuntimeData(rt));
    bool const usedLegacyUnoApi = data->usedLegacyUnoApi;
    auto registrations = std::move(data->registrations);
    data->clear();
    JS_FreeRuntime(rt);
    if (exc)
    {
        throw *exc;
    }
    return {std::move(result), usedLegacyUnoApi, std::move(registrations)};
}

void jsuno::deliverProxyResult(std::string_view callId, std::string_view jsonValue)
{
    std::lock_guard lock(g_pendingProxyResultsMutex);
    auto const it = g_pendingProxyResults.find(callId);
    if (it == g_pendingProxyResults.end())
    {
        return;
    }
    it->second.state = PendingProxyResult::State::Delivered;
    it->second.json = jsonValue;
}

// Unblock the ProxyInvocation::invoke spinning on callId by marking its pending entry as
// cancelled, so a closed iframe can't leave the kit waiting forever:
void jsuno::cancelProxyCall(std::string_view callId)
{
    std::lock_guard lock(g_pendingProxyResultsMutex);
    auto const it = g_pendingProxyResults.find(callId);
    if (it != g_pendingProxyResults.end())
    {
        it->second.state = PendingProxyResult::State::Cancelled;
    }
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
