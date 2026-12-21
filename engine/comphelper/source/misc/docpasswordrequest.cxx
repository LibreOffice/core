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


#include <comphelper/docpasswordrequest.hxx>
#include <cpo/task/DocumentMSPasswordRequest2.hpp>
#include <cpo/task/DocumentPasswordRequest2.hpp>
#include <cpo/task/PasswordRequest.hpp>
#include <cpo/task/XInteractionAbort.hpp>
#include <cpo/task/XInteractionPassword2.hpp>
#include <cppuhelper/implbase.hxx>

using ::cpo::uno::Any;
using ::cpo::uno::Reference;
using ::cpo::uno::Sequence;
using ::cpo::uno::XInterface;
using ::cpo::task::InteractionClassification_QUERY;
using ::cpo::task::DocumentMSPasswordRequest2;
using ::cpo::task::DocumentPasswordRequest2;
using ::cpo::task::PasswordRequest;
using ::cpo::task::PasswordRequestMode;
using ::cpo::task::XInteractionAbort;
using ::cpo::task::XInteractionContinuation;
using ::cpo::task::XInteractionPassword2;

namespace comphelper {

class AbortContinuation : public ::cppu::WeakImplHelper< XInteractionAbort >
{
public:
    virtual void select() override {}
};

class PasswordContinuation : public ::cppu::WeakImplHelper< XInteractionPassword2 >
{
public:
    explicit     PasswordContinuation() : mbReadOnly( false ), mbSelected( false ) {}

    bool     isSelected() const { return mbSelected; }

    virtual void select() override { mbSelected = true; }

    virtual void setPassword( const OUString& rPass ) override { maPassword = rPass; }
    virtual OUString getPassword() override { return maPassword; }

    virtual void setPasswordToModify( const OUString& rPass ) override { maModifyPassword = rPass; }
    virtual OUString getPasswordToModify() override { return maModifyPassword; }

    virtual void setRecommendReadOnly( bool bReadOnly ) override { mbReadOnly = bReadOnly; }
    virtual bool getRecommendReadOnly() override { return mbReadOnly; }

private:
    OUString            maPassword;
    OUString            maModifyPassword;
    bool            mbReadOnly;
    bool            mbSelected;
};


SimplePasswordRequest::SimplePasswordRequest()
{
    PasswordRequest aRequest( OUString(), Reference< XInterface >(),
        InteractionClassification_QUERY, cpo::task::PasswordRequestMode_PASSWORD_CREATE );
    maRequest <<= aRequest;

    mxAbort = new AbortContinuation;
    mxPassword = new PasswordContinuation;
}

SimplePasswordRequest::~SimplePasswordRequest()
{
}

bool SimplePasswordRequest::isPassword() const
{
    return mxPassword->isSelected();
}

OUString SimplePasswordRequest::getPassword() const
{
    return mxPassword->getPassword();
}

Any SimplePasswordRequest::getRequest()
{
    return maRequest;
}

Sequence< Reference< XInteractionContinuation > > SimplePasswordRequest::getContinuations()
{
    return { mxAbort, mxPassword };
}


DocPasswordRequest::DocPasswordRequest( DocPasswordRequestType eType,
        PasswordRequestMode eMode, const OUString& rDocumentUrl, bool bPasswordToModify )
{
    switch( eType )
    {
        case DocPasswordRequestType::Standard:
        {
            DocumentPasswordRequest2 aRequest( OUString(), Reference< XInterface >(),
                InteractionClassification_QUERY, eMode, rDocumentUrl, bPasswordToModify );
            maRequest <<= aRequest;
        }
        break;
        case DocPasswordRequestType::MS:
        {
            DocumentMSPasswordRequest2 aRequest( OUString(), Reference< XInterface >(),
                InteractionClassification_QUERY, eMode, rDocumentUrl, bPasswordToModify );
            maRequest <<= aRequest;
        }
        break;
        /*  no 'default', so compilers will complain about missing
            implementation of a new enum value. */
    }

    mxAbort = new AbortContinuation;
    mxPassword = new PasswordContinuation;
}

DocPasswordRequest::~DocPasswordRequest()
{
}

bool DocPasswordRequest::isPassword() const
{
    return mxPassword->isSelected();
}

OUString DocPasswordRequest::getPassword() const
{
    return mxPassword->getPassword();
}

OUString DocPasswordRequest::getPasswordToModify() const
{
    return mxPassword->getPasswordToModify();
}

bool DocPasswordRequest::getRecommendReadOnly() const
{
    return mxPassword->getRecommendReadOnly();
}

Any DocPasswordRequest::getRequest()
{
    return maRequest;
}

Sequence< Reference< XInteractionContinuation > > DocPasswordRequest::getContinuations()
{
    return { mxAbort, mxPassword };
}


} // namespace comphelper

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
