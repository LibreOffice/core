/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <optional>
#include <set>
#include <string_view>

#include <clang/AST/ParentMapContext.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Frontend/CompilerInstance.h>
#include <clang/Frontend/FrontendPluginRegistry.h>
#include <clang/Lex/Lexer.h>

using namespace clang;

namespace
{

/// Reports a diagnostic at the specified location.
clang::DiagnosticBuilder report(clang::ASTContext* context, const std::string& string,
                                clang::SourceLocation location, const std::string& category)
{
    clang::DiagnosticsEngine& engine = context->getDiagnostics();
    clang::DiagnosticIDs::Level level = clang::DiagnosticIDs::Level::Warning;
    if (engine.getWarningsAsErrors())
        level = clang::DiagnosticIDs::Level::Error;
    std::string formatString = string + " [coplugin:" + category + "]";
    return engine.Report(location, engine.getDiagnosticIDs()->getCustomDiagID(level, formatString));
}

// Whether a comment that contains "[-coplugin:<category>]" ends on the line of the location, before
// it, or on the line before that (same as the [-loplugin:<name>] comments of the engine's
// loplugin):
bool isSuppressed(
    clang::ASTContext & context, clang::SourceLocation location, std::string const & category)
{
    auto const & sourceManager = context.getSourceManager();
    auto const [file, offset] = sourceManager.getDecomposedLoc(
        sourceManager.getSpellingLoc(location));
    bool invalid = false;
    auto const line = sourceManager.getLineNumber(file, offset, &invalid);
    if (invalid) {
        return false;
    }
    auto const buffer = sourceManager.getBufferData(file, &invalid);
    if (invalid) {
        return false;
    }
    auto const begin = sourceManager.getFileOffset(
        sourceManager.translateLineCol(file, line == 1 ? 1 : line - 1, 1));
    // Lex from the start of the file (as a comment that spans several lines can start earlier):
    clang::Lexer lexer(
        sourceManager.getLocForStartOfFile(file), context.getLangOpts(), buffer.begin(),
        buffer.begin(), buffer.end());
    lexer.SetCommentRetentionState(true);
    auto const label = "[-coplugin:" + category + "]";
    for (;;) {
        clang::Token token;
        lexer.LexFromRawLexer(token);
        auto const tokenOffset = sourceManager.getFileOffset(token.getLocation());
        if (token.is(clang::tok::eof) || tokenOffset >= offset) {
            return false;
        }
        if (token.is(clang::tok::comment) && tokenOffset + token.getLength() > begin
            && buffer.substr(tokenOffset, token.getLength()).contains(label))
        {
            return true;
        }
    }
}

/// Finds uses of lambda captures where the variable is captured by reference, but the variable is a
/// parameter of a function, so the capture should be by value, unless the lambda is only called
/// before the function returns.
class CaptureCheck : public clang::ast_matchers::MatchFinder::MatchCallback
{
public:
    static clang::DeclContext const * skipInlineNamespaces(clang::DeclContext const * context) {
        while (context->isInlineNamespace()) {
            context = context->getParent();
        }
        return context;
    }

    static bool isStdOrStdRanges(clang::DeclContext const * context) {
        context = skipInlineNamespaces(context);
        if (context->isStdNamespace()) {
            return true;
        }
        auto const namespaceDecl = llvm::dyn_cast<clang::NamespaceDecl>(context);
        return namespaceDecl != nullptr && namespaceDecl->getIdentifier() != nullptr
            && namespaceDecl->getName() == "ranges"
            && skipInlineNamespaces(namespaceDecl->getParent())->isStdNamespace();
    }

    // Whether the declaration, as name lookup found it (possibly through a using-declaration), is
    // one of the functions (or the function objects in std::ranges) that only call a callable
    // argument before they return (std::for_each and std::for_each_n are missing, as they return
    // it, and so are std::ranges::views, as they keep it):
    static bool isCallingStdFunction(clang::NamedDecl const * found) {
        static std::set<std::string_view> const names{
            "accumulate", "adjacent_difference", "adjacent_find", "all_of", "any_of", "apply",
            "binary_search", "call_once", "clamp", "contains", "contains_subrange", "copy_if",
            "count", "count_if", "ends_with", "equal", "equal_range", "erase_if",
            "exclusive_scan", "find", "find_end", "find_first_of", "find_if", "find_if_not",
            "find_last", "find_last_if", "find_last_if_not", "fold_left", "fold_left_first",
            "fold_left_first_with_iter", "fold_left_with_iter", "fold_right", "fold_right_last",
            "generate", "generate_n", "includes", "inclusive_scan", "inner_product",
            "inplace_merge", "invoke", "invoke_r", "is_heap", "is_heap_until", "is_partitioned",
            "is_permutation", "is_sorted", "is_sorted_until", "lexicographical_compare",
            "lower_bound", "make_heap", "max", "max_element", "merge", "min", "min_element",
            "minmax", "minmax_element", "mismatch", "next_permutation", "none_of", "nth_element",
            "partial_sort", "partial_sort_copy", "partial_sum", "partition", "partition_copy",
            "partition_point", "pop_heap", "prev_permutation", "push_heap", "reduce",
            "remove_copy_if", "remove_if", "replace_copy_if", "replace_if", "search", "search_n",
            "set_difference", "set_intersection", "set_symmetric_difference", "set_union",
            "sort", "sort_heap", "stable_partition", "stable_sort", "starts_with", "transform",
            "transform_exclusive_scan", "transform_inclusive_scan", "transform_reduce", "unique",
            "unique_copy", "upper_bound", "visit"};
        if (found->getIdentifier() == nullptr || !isStdOrStdRanges(found->getDeclContext())
            || names.count(found->getName()) == 0)
        {
            return false;
        }
        auto decl = found->getUnderlyingDecl();
        if (auto const functionTemplate = llvm::dyn_cast<clang::FunctionTemplateDecl>(decl)) {
            decl = functionTemplate->getTemplatedDecl();
        }
        return !llvm::isa<clang::CXXMethodDecl>(decl);
    }

    static bool isCallingStdFunctionCall(clang::CallExpr const * call) {
        auto const callee = call->getCallee()->IgnoreImplicit();
        if (auto const ref = llvm::dyn_cast<clang::DeclRefExpr>(callee)) {
            return isCallingStdFunction(ref->getFoundDecl());
        }
        // In a template, the callee can still be an unresolved set of overloads:
        auto const lookup = llvm::dyn_cast<clang::UnresolvedLookupExpr>(callee);
        if (lookup == nullptr || lookup->getNumDecls() == 0) {
            return false;
        }
        for (auto const decl: lookup->decls()) {
            if (!isCallingStdFunction(decl)) {
                return false;
            }
        }
        return true;
    }

    // Whether the closure object that the expression yields is only called, either right there or
    // by one of the std functions above (or, if variableAllowed, through a local variable that it
    // initializes and that is only called that way):
    static bool isOnlyCalled(
        clang::ASTContext & context, clang::Expr const * expression, clang::QualType closureType,
        bool variableAllowed)
    {
        for (;;) {
            auto const parents = context.getParents(*expression);
            if (parents.size() != 1) {
                return false;
            }
            if (auto const var = parents[0].get<clang::VarDecl>()) {
                return variableAllowed && isOnlyCalledVariable(context, var, closureType);
            }
            auto const parent = parents[0].get<clang::Expr>();
            if (parent == nullptr) {
                return false;
            }
            if (auto const call = llvm::dyn_cast<clang::CXXOperatorCallExpr>(parent)) {
                if (call->getOperator() != clang::OO_Call) {
                    return false;
                }
                if (call->getArg(0) == expression) {
                    return true;
                }
                auto const object = llvm::dyn_cast<clang::DeclRefExpr>(
                    call->getArg(0)->IgnoreImplicit());
                return object != nullptr && isCallingStdFunction(object->getFoundDecl());
            }
            if (auto const call = llvm::dyn_cast<clang::CallExpr>(parent)) {
                return isCallingStdFunctionCall(call);
            }
            auto const construct = llvm::dyn_cast<clang::CXXConstructExpr>(parent);
            if (!(llvm::isa<
                      clang::FullExpr, clang::ImplicitCastExpr, clang::MaterializeTemporaryExpr,
                      clang::CXXBindTemporaryExpr, clang::ParenExpr>(parent)
                  || (construct != nullptr
                      && context.hasSameUnqualifiedType(construct->getType(), closureType))))
            {
                return false;
            }
            expression = parent;
        }
    }

    static bool isOnlyCalledVariable(
        clang::ASTContext & context, clang::VarDecl const * var, clang::QualType closureType)
    {
        using namespace clang::ast_matchers;
        if (!var->isLocalVarDecl() || var->isStaticLocal()
            || !context.hasSameUnqualifiedType(var->getType().getNonReferenceType(), closureType))
        {
            return false;
        }
        auto const function = llvm::dyn_cast_or_null<clang::FunctionDecl>(
            var->getParentFunctionOrMethod());
        if (function == nullptr || function->getBody() == nullptr) {
            return false;
        }
        for (auto const & node:
             match(findAll(declRefExpr(to(varDecl(equalsNode(var)))).bind("ref")),
                   *function->getBody(), context))
        {
            auto const ref = node.getNodeAs<clang::DeclRefExpr>("ref");
            // A use within another lambda can be called for as long as that lambda lives:
            if (ref->refersToEnclosingVariableOrCapture()
                || !isOnlyCalled(context, ref, closureType, false))
            {
                return false;
            }
        }
        return true;
    }

    bool ignoreCapture(const clang::LambdaCapture& capture,
                       const std::set<const clang::ParmVarDecl*>& functionParams)
    {
        if (!capture.capturesVariable())
        {
            return true;
        }

        if (capture.getCaptureKind() != clang::LCK_ByRef)
        {
            return true;
        }

        auto lambdaParm = llvm::dyn_cast<clang::ParmVarDecl>(capture.getCapturedVar());
        if (!lambdaParm)
        {
            return true;
        }

        auto it = functionParams.find(lambdaParm);
        if (it == functionParams.end())
        {
            return true;
        }

        return false;
    }

    void run(const clang::ast_matchers::MatchFinder::MatchResult& result) override
    {
        const clang::FunctionDecl* functionDecl =
            result.Nodes.getNodeAs<clang::CXXConstructorDecl>("constructorDecl");
        if (!functionDecl)
        {
            functionDecl = result.Nodes.getNodeAs<clang::CXXMethodDecl>("methodDecl");
        }

        std::set<const clang::ParmVarDecl*> functionParams;
        for (const clang::ParmVarDecl* functionParm : functionDecl->parameters())
        {
            functionParams.insert(functionParm);
        }

        const auto lambdaExpr = result.Nodes.getNodeAs<clang::LambdaExpr>("lambdaExpr");
        if (!lambdaExpr)
        {
            return;
        }

        std::optional<bool> onlyCalled;
        for (auto captureIt = lambdaExpr->capture_begin(); captureIt != lambdaExpr->capture_end();
             ++captureIt)
        {
            const clang::LambdaCapture& capture = *captureIt;
            if (ignoreCapture(capture, functionParams))
            {
                continue;
            }

            clang::SourceManager& sourceManager = result.Context->getSourceManager();
            if (sourceManager.isInSystemHeader(capture.getLocation()))
            {
                continue;
            }

            if (isSuppressed(*result.Context, capture.getLocation(), "capture")) {
                continue;
            }

            if (!onlyCalled) {
                onlyCalled = isOnlyCalled(*result.Context, lambdaExpr, lambdaExpr->getType(), true);
            }
            if (*onlyCalled) {
                return;
            }

            clang::SourceRange range(capture.getLocation());
            clang::SourceLocation location(range.getBegin());
            report(result.Context,
                   "function parameter captured by reference, capture by value instead", location,
                   "capture")
                << range;
        }
    }

    static clang::ast_matchers::StatementMatcher makeMatcher()
    {
        using namespace clang::ast_matchers;
        return lambdaExpr(
                   anyOf(hasAncestor(cxxConstructorDecl(isDefinition()).bind("constructorDecl")),
                         hasAncestor(cxxMethodDecl(hasAncestor(lambdaExpr())).bind("methodDecl"))))
            .bind("lambdaExpr");
    }
};

/// Finds locations where CheckFileInfo is allocated on the stack.
class RefcountingCheck : public clang::ast_matchers::MatchFinder::MatchCallback
{
public:
    void run(const clang::ast_matchers::MatchFinder::MatchResult& result) override
    {
        const clang::VarDecl* varDecl =
            result.Nodes.getNodeAs<clang::VarDecl>("varDecl");

        clang::SourceManager& sourceManager = result.Context->getSourceManager();
        if (sourceManager.isInSystemHeader(varDecl->getLocation()))
        {
            return;
        }
        if (isSuppressed(*result.Context, varDecl->getLocation(), "refcounting")) {
            return;
        }

        clang::SourceRange range(varDecl->getLocation());
        clang::SourceLocation location(range.getBegin());
        report(result.Context, "instance allocated on the stack, create it with std::shared_ptr",
               location, "refcounting")
            << range;
    }

    static clang::ast_matchers::DeclarationMatcher makeMatcher()
    {
        using namespace clang::ast_matchers;
        return varDecl(hasType(cxxRecordDecl(anyOf(
                           hasName("CheckFileInfo"), hasName("SocketPoll"),
                           isDerivedFrom(anyOf(hasName("CheckFileInfo"), hasName("SocketPoll")))))))
            .bind("varDecl");
    }
};

/// only "SocketPoll" should have std::shared_ptr<Socket> as a member.
/// Everything else should have std::weak_ptr<Socket> of those.
class SocketPollCheck : public clang::ast_matchers::MatchFinder::MatchCallback
{
public:
    void run(const clang::ast_matchers::MatchFinder::MatchResult& result) override
    {
        const clang::FieldDecl* fieldDecl =
            result.Nodes.getNodeAs<clang::FieldDecl>("fieldDecl");

        clang::SourceManager& sourceManager = result.Context->getSourceManager();
        if (sourceManager.isInSystemHeader(fieldDecl->getLocation()))
        {
            return;
        }
        if (isSuppressed(*result.Context, fieldDecl->getLocation(), "socketPoll")) {
            return;
        }
        auto recordDecl = fieldDecl->getParent();
        if (recordDecl && recordDecl->getIdentifier()
            && (recordDecl->getName() == "SocketPoll" || recordDecl->getName() == "SocketDisposition"))
        {
            return;
        }

        clang::SourceRange range(fieldDecl->getLocation());
        clang::SourceLocation location(range.getBegin());

        // we trust the code in here
#if __clang_major__ > 15
        if (sourceManager.getFilename(location).ends_with("Socket.cpp"))
#else
        // At least 15.0.7 needs this
        if (sourceManager.getFilename(location).endswith("Socket.cpp"))
#endif
        {
            return;
        }

        report(result.Context, "Only SocketPoll can have std::shared_ptr<Socket> as a member. Everything else should have std::weak_ptr<Socket>",
               location, "socketPoll")
            << range;
    }

    static clang::ast_matchers::DeclarationMatcher makeMatcher()
    {
        using namespace clang::ast_matchers;
        return fieldDecl(
                    hasType(
                        classTemplateSpecializationDecl(
                            hasName("std::shared_ptr"),
                            hasAnyTemplateArgument(
                                refersToType(
                                    recordType(
                                        hasDeclaration(
                                            cxxRecordDecl(isSameOrDerivedFrom("Socket")))))))))
            .bind("fieldDecl");
    }
};

/// Builds a list of checks to be executed.
class CheckRegistry
{
public:
    CheckRegistry()
    {
        _finder.addMatcher(CaptureCheck::makeMatcher(), &_captureCheck);
        _finder.addMatcher(RefcountingCheck::makeMatcher(), &_refcountingCheck);
        _finder.addMatcher(SocketPollCheck::makeMatcher(), &_socketPollCheck);
    }

    std::unique_ptr<ASTConsumer> makeASTConsumer() { return _finder.newASTConsumer(); }

private:
    clang::ast_matchers::MatchFinder _finder;
    CaptureCheck _captureCheck;
    RefcountingCheck _refcountingCheck;
    SocketPollCheck _socketPollCheck;
};

/// Connects CheckRegistry to an already existing compiler instance.
class COPluginAction : public PluginASTAction
{
public:
    std::unique_ptr<ASTConsumer> CreateASTConsumer(CompilerInstance& ci, llvm::StringRef) override
    {
        // Use placement new to keep this alive till the AST context is alive.
        void* buf = ci.getASTContext().Allocate<CheckRegistry>();
        auto registry = new (buf) CheckRegistry();
        return registry->makeASTConsumer();
    }

    bool ParseArgs(const CompilerInstance&, const std::vector<std::string>&) override
    {
        return true;
    }
};

} // namespace

static FrontendPluginRegistry::Add<COPluginAction> X("coplugin", "COOL plugin");

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
