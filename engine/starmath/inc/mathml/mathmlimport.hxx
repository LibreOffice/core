/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * This file incorporates work covered by the following license notice:
 *
 *   Licensed to the Apache Software Foundation (ASF) under one or more
 *   contributor license agreements. See the NOTICE file distributed
 *   with this work for additional information regarding copyright
 *   ownership. The ASF licenses this file to you under the Apache
 *   License, Version 2.0 (the "License"); you may not use this file
 *   except in compliance with the License. You may obtain a copy of
 *   the License at http://www.apache.org/licenses/LICENSE-2.0 .
 */

#pragma once

#include <utility>
#include <xmloff/xmlimp.hxx>
#include <comphelper/errcode.hxx>

#include <deque>
#include <memory>

class SmNode;
class SmParser5;
class SfxMedium;
namespace com::sun::star
{
namespace beans
{
class XPropertySet;
}
}
class SmModel;

typedef std::deque<std::unique_ptr<SmNode>> SmNodeStack;

class SmXMLImportWrapper
{
    rtl::Reference<SmModel> m_xModel;

private:
    // Use customized entities
    bool m_bUseHTMLMLEntities;
    /// Enabled by the "RejectLossy" FilterOptions token. Fails on content loss or >10000 cells.
    bool m_bRejectLossy;

public:
    explicit SmXMLImportWrapper(rtl::Reference<SmModel> xRef)
        : m_xModel(std::move(xRef))
        , m_bUseHTMLMLEntities(false)
        , m_bRejectLossy(false)
    {
    }

    ErrCode Import(SfxMedium& rMedium);
    void useHTMLMLEntities(bool bUseHTMLMLEntities) { m_bUseHTMLMLEntities = bUseHTMLMLEntities; }
    void rejectLossy(bool bRejectLossy) { m_bRejectLossy = bRejectLossy; }

    static ErrCode
    ReadThroughComponent(const cpo::uno::Reference<css::io::XInputStream>& xInputStream,
                         const cpo::uno::Reference<css::lang::XComponent>& xModelComponent,
                         cpo::uno::Reference<cpo::uno::XComponentContext> const& rxContext,
                         cpo::uno::Reference<css::beans::XPropertySet> const& rPropSet,
                         const char* pFilterName, bool bEncrypted, bool bUseHTMLMLEntities,
                         bool bRejectLossy = false);

    static ErrCode
    ReadThroughComponent(const cpo::uno::Reference<css::embed::XStorage>& xStorage,
                         const cpo::uno::Reference<css::lang::XComponent>& xModelComponent,
                         const char* pStreamName,
                         cpo::uno::Reference<cpo::uno::XComponentContext> const& rxContext,
                         cpo::uno::Reference<css::beans::XPropertySet> const& rPropSet,
                         const char* pFilterName, bool bUseHTMLMLEntities,
                         bool bRejectLossy = false);
};

class SmXMLImport final : public SvXMLImport
{
    SmNodeStack aNodeStack;
    bool bSuccess;
    int nParseDepth;
    OUString aText;
    sal_Int16 mnSmSyntaxVersion;
    bool m_bLossy;
    /// Set when any StarMath annotation, root or nested, ends with a loss. Never cleared.
    bool m_bAnnotationLossy;
    /// Rejects changes to content or meaning, parse errors, and tables over 10000 cells.
    /// Accepts spacing and sizing differences (mpadded, mspace widths, mathsize, bevelled).
    /// Misses color and font attributes on operators and layout elements, background colors on
    /// tokens and <mstyle>, and table lines.
    bool m_bRejectLossy;
    std::unique_ptr<SmParser5> m_pStrictParser;

public:
    SmXMLImport(const cpo::uno::Reference<cpo::uno::XComponentContext>& rContext,
                OUString const& implementationName, SvXMLImportFlags nImportFlags);
    virtual ~SmXMLImport() noexcept override;

    void endDocument() override;

    SvXMLImportContext* CreateFastContext(
        sal_Int32 nElement,
        const cpo::uno::Reference<css::xml::sax::XFastAttributeList>& xAttrList) override;

    SmNodeStack& GetNodeStack() { return aNodeStack; }

    bool GetSuccess() const { return bSuccess; }
    void SetLossy() { m_bLossy = true; }
    bool IsLossy() const { return m_bLossy; }
    void RestoreLossy(bool bLossy) { m_bLossy = bLossy; }
    void SetAnnotationLossy() { m_bAnnotationLossy = true; }
    bool IsAnnotationLossy() const { return m_bAnnotationLossy; }
    void SetRejectLossy(bool bRejectLossy) { m_bRejectLossy = bRejectLossy; }
    bool IsRejectLossy() const { return m_bRejectLossy; }
    SmParser5& GetStrictParser();
    [[nodiscard]] const OUString& GetText() const { return aText; }
    void SetText(const OUString& rStr) { aText = rStr; }

    virtual void
    SetViewSettings(const cpo::uno::Sequence<css::beans::PropertyValue>& aViewProps) override;
    virtual void SetConfigurationSettings(
        const cpo::uno::Sequence<css::beans::PropertyValue>& aViewProps) override;

    void IncParseDepth() { ++nParseDepth; }
    bool TooDeep() const { return nParseDepth >= 2048; }
    void DecParseDepth() { --nParseDepth; }
    void SetSmSyntaxVersion(sal_Int16 nSmSyntaxVersion) { mnSmSyntaxVersion = nSmSyntaxVersion; }
    sal_Int16 GetSmSyntaxVersion() const { return mnSmSyntaxVersion; }
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
