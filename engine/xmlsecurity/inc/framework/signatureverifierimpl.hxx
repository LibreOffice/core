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

#include <com/sun/star/xml/crypto/sax/XSignatureVerifyResultBroadcaster.hpp>
#include <com/sun/star/lang/XInitialization.hpp>
#include <com/sun/star/lang/XServiceInfo.hpp>
#include <cppuhelper/implbase.hxx>

#include <framework/signatureengine.hxx>

namespace com::sun::star::xml::crypto { class XXMLSecurityContext; }

typedef cppu::ImplInheritanceHelper
<
    SignatureEngine,
    css::xml::crypto::sax::XSignatureVerifyResultBroadcaster,
    css::lang::XInitialization,
    css::lang::XServiceInfo
> SignatureVerifierImpl_Base;

class SignatureVerifierImpl final : public SignatureVerifierImpl_Base
/****** SignatureVerifier.hxx/CLASS SignatureVerifierImpl *********************
 *
 *   NAME
 *  SignatureVerifierImpl -- verifies a signature
 *
 *   FUNCTION
 *  Collects all resources for a signature verification, then verifies the
 *  signature by invoking a xmlsec-based signature bridge component.
 ******************************************************************************/
{
private:
    cpo::uno::Reference< css::xml::crypto::XXMLSecurityContext > m_xXMLSecurityContext;
    /// Certificate whose key must verify the signature, null to use ds:KeyInfo.
    cpo::uno::Reference<cpo::security::XCertificate> m_xSigningCertificate;
    /// Certificate whose key verified the signature, null if none did.
    cpo::uno::Reference<cpo::security::XCertificate> m_xVerifiedCertificate;

    virtual void notifyResultListener() const override;
    virtual void startEngine( const rtl::Reference<XMLSignatureTemplateImpl>& xSignatureTemplate) override;

public:
    explicit SignatureVerifierImpl();
    virtual ~SignatureVerifierImpl() override;

    /* XSignatureVerifyResultBroadcaster */
    virtual void addSignatureVerifyResultListener(
        const cpo::uno::Reference< css::xml::crypto::sax::XSignatureVerifyResultListener >& listener ) override;
    virtual void removeSignatureVerifyResultListener(
        const cpo::uno::Reference< css::xml::crypto::sax::XSignatureVerifyResultListener >& listener ) override;

    /* XInitialization */
    virtual void initialize(
        const cpo::uno::Sequence< cpo::uno::Any >& aArguments ) override;

    /* XServiceInfo */
    virtual OUString getImplementationName(  ) override;
    virtual bool supportsService( const OUString& ServiceName ) override;
    virtual cpo::uno::Sequence< OUString > getSupportedServiceNames(  ) override;

    void SetSigningCertificate(cpo::uno::Reference<cpo::security::XCertificate> const& xCertificate)
    {
        m_xSigningCertificate = xCertificate;
    }
    cpo::uno::Reference<cpo::security::XCertificate> const& GetVerifiedCertificate() const
    {
        return m_xVerifiedCertificate;
    }

    void updateSignature( const cpo::uno::Reference< css::xml::crypto::XXMLSignature >& xSignature,
                          const cpo::uno::Reference< css::xml::crypto::XXMLSecurityContext >& xContext ) { m_xXMLSignature = xSignature; m_xXMLSecurityContext = xContext; }
};

/// @throws cpo::uno::RuntimeException
OUString SignatureVerifierImpl_getImplementationName();

/// @throws cpo::uno::RuntimeException
cpo::uno::Sequence< OUString > SignatureVerifierImpl_getSupportedServiceNames(  );


/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
