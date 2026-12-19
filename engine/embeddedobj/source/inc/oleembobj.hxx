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

#include <cpo/uno/Sequence.hxx>
#include <cpo/uno/Reference.hxx>
#include <com/sun/star/embed/XEmbeddedObject.hpp>
#include <com/sun/star/embed/XEmbeddedOleObject.hpp>
#include <com/sun/star/embed/XInplaceObject.hpp>
#include <com/sun/star/embed/XEmbedPersist.hpp>
#include <com/sun/star/embed/XLinkageSupport.hpp>
#include <com/sun/star/container/XChild.hpp>
#include <com/sun/star/util/XCloseListener.hpp>
#include <com/sun/star/io/XActiveDataStreamer.hpp>
#include <com/sun/star/lang/XInitialization.hpp>
#include <com/sun/star/lang/XServiceInfo.hpp>
#include <cpo/uno/XComponentContext.hpp>
#include <cppuhelper/implbase.hxx>
#include <rtl/ref.hxx>

#include <osl/thread.h>
#include <memory>

namespace comphelper {
    class OMultiTypeInterfaceContainerHelper2;
}

class VerbExecutionController
{
    // the following mutex is allowed to be locked only for variables initialization, so no deadlock can be caused
    ::osl::Mutex    m_aVerbExecutionMutex;

    sal_Int32 m_nNotificationLock;

#ifdef _WIN32
    bool m_bWasEverActive;
    bool m_bVerbExecutionInProgress;
    oslThreadIdentifier m_nVerbExecutionThreadIdentifier;
    bool m_bChangedOnVerbExecution;
#endif

public:

    VerbExecutionController()
    : m_nNotificationLock( 0 )
#ifdef _WIN32
    , m_bWasEverActive( false )
    , m_bVerbExecutionInProgress( false )
    , m_nVerbExecutionThreadIdentifier( 0 )
    , m_bChangedOnVerbExecution( false )
#endif
    {}

#ifdef _WIN32
    void StartControlExecution();
    bool EndControlExecution_WasModified();
    void ModificationNotificationIsDone();
    // no need to lock anything to check the value of the numeric members
    bool CanDoNotification() { return ( !m_bVerbExecutionInProgress && !m_bWasEverActive && !m_nNotificationLock ); }
    // ... or to change it
    void ObjectIsActive() { m_bWasEverActive = true; }
#endif
    void LockNotification();
    void UnlockNotification();
};

class VerbExecutionControllerGuard
{
    VerbExecutionController& m_rController;
public:

    VerbExecutionControllerGuard( VerbExecutionController& rController )
    : m_rController( rController )
    {
        m_rController.LockNotification();
    }

    ~VerbExecutionControllerGuard()
    {
        m_rController.UnlockNotification();
    }
};


class OleComponent;
class OwnView_Impl;
/**
 * Represents an OLE object that has native data and we try to let an external
 * application handle that data.
 */
class OleEmbeddedObject : public ::cppu::WeakImplHelper
                        < css::embed::XEmbeddedObject
                        , css::embed::XEmbeddedOleObject
                        , css::embed::XEmbedPersist
                        , css::embed::XLinkageSupport
                        , css::embed::XInplaceObject
                        , css::container::XChild
                        , css::io::XActiveDataStreamer
                        , css::lang::XInitialization
                        , css::lang::XServiceInfo >
{
    friend class OleComponent;

    ::osl::Mutex    m_aMutex;

    rtl::Reference<OleComponent> m_pOleComponent;

    std::unique_ptr<::comphelper::OMultiTypeInterfaceContainerHelper2> m_pInterfaceContainer;

    bool m_bReadOnly;

    bool m_bDisposed;
    sal_Int32 m_nObjectState;
    sal_Int32 m_nTargetState;
    sal_Int32 m_nUpdateMode;

    cpo::uno::Reference< cpo::uno::XComponentContext > m_xContext;

    cpo::uno::Sequence< sal_Int8 > m_aClassID;
    OUString m_aClassName;

    cpo::uno::Reference< css::embed::XEmbeddedClient > m_xClientSite;

    OUString m_aContainerName;

    cpo::uno::Reference< css::util::XCloseListener > m_xClosePreventer;

    bool m_bWaitSaveCompleted;
    bool m_bNewVisReplInStream;
    cpo::uno::Reference< css::io::XStream > m_xNewCachedVisRepl;
    OUString m_aNewEntryName;
    cpo::uno::Reference< css::embed::XStorage > m_xNewParentStorage;
    cpo::uno::Reference< css::io::XStream > m_xNewObjectStream;
    bool m_bStoreLoaded;

    cpo::uno::Reference< css::io::XStream > m_xCachedVisualRepresentation;
    bool m_bVisReplInitialized;
    bool m_bVisReplInStream;
    bool m_bStoreVisRepl;

    bool m_bIsLink;

    // TODO/LATER: may need to cache more than one aspect in future
    bool m_bHasCachedSize; // the object has cached size
    css::awt::Size m_aCachedSize;
    sal_Int64 m_nCachedAspect;

    bool m_bHasSizeToSet;  // the object has cached size that should be set to OLE component
    css::awt::Size m_aSizeToSet; // this size might be different from the cached one ( scaling is applied )
    sal_Int64 m_nAspectToSet;


    // cache the status of the object
    // TODO/LATER: may need to cache more than one aspect in future
    bool m_bGotStatus;
    sal_Int64 m_nStatus;
    sal_Int64 m_nStatusAspect;

    // embedded object related stuff
    OUString m_aEntryName;
    cpo::uno::Reference< css::embed::XStorage > m_xParentStorage;
    cpo::uno::Reference< css::io::XStream > m_xObjectStream;

    // link related stuff
    OUString m_aLinkURL; // ???

    // points to own view provider if the object has no server
    rtl::Reference<OwnView_Impl> m_xOwnView;

    // whether the object should be initialized from clipboard in case of default initialization
    bool m_bFromClipboard;

    OUString m_aTempURL;

    OUString m_aTempDumpURL;

    // STAMPIT solution
    // the following member is used during verb execution to detect whether the verb execution modifies the object
    VerbExecutionController m_aVerbExecutionController;

    // if the following member is set, the object works in wrapper mode
    cpo::uno::Reference< css::embed::XEmbeddedObject > m_xWrappedObject;
    bool m_bTriedConversion;
    OUString m_aFilterName; // if m_bTriedConversion, then the filter detected by that

    cpo::uno::Reference< cpo::uno::XInterface > m_xParent;

    /// If it is allowed to modify entries in the stream of the OLE storage.
    bool m_bStreamReadOnly = false;

protected:
    /// @throws cpo::uno::Exception
    cpo::uno::Reference< css::io::XStream > TryToGetAcceptableFormat_Impl(
                                    const cpo::uno::Reference< css::io::XStream >& xStream );

    /// @throws css::io::IOException
    /// @throws cpo::uno::RuntimeException
    cpo::uno::Reference< css::io::XStream > GetNewFilledTempStream_Impl(
                                    const cpo::uno::Reference< css::io::XInputStream >& xInStream );
#ifdef _WIN32
    void SwitchComponentToRunningState_Impl(osl::ResettableMutexGuard& guard);
#endif
    void MakeEventListenerNotification_Impl( const OUString& aEventName, osl::ResettableMutexGuard& guard );
#ifdef _WIN32
    void StateChangeNotification_Impl( bool bBeforeChange, sal_Int32 nOldState, sal_Int32 nNewState, osl::ResettableMutexGuard& guard );
    cpo::uno::Reference< css::io::XOutputStream > GetStreamForSaving();


    cpo::uno::Sequence< sal_Int32 > GetIntermediateVerbsSequence_Impl( sal_Int32 nNewState );

    static cpo::uno::Sequence< sal_Int32 > GetReachableStatesList_Impl(
                        const cpo::uno::Sequence< css::embed::VerbDescriptor >& aVerbList );
#endif

    void Dispose(osl::ResettableMutexGuard* guard = nullptr);

    void SwitchOwnPersistence(
                const cpo::uno::Reference< css::embed::XStorage >& xNewParentStorage,
                const cpo::uno::Reference< css::io::XStream >& xNewObjectStream,
                const OUString& aNewName );

    void SwitchOwnPersistence(
                const cpo::uno::Reference< css::embed::XStorage >& xNewParentStorage,
                const OUString& aNewName );

    void GetRidOfComponent(osl::ResettableMutexGuard* guard);

    /// @throws cpo::uno::Exception
    void StoreToLocation_Impl(
                            const cpo::uno::Reference< css::embed::XStorage >& xStorage,
                            const OUString& sEntName,
                            const cpo::uno::Sequence< css::beans::PropertyValue >& lObjArgs,
                            bool bSaveAs,
                            osl::ResettableMutexGuard& rGuard);
#ifdef _WIN32
    /// @throws cpo::uno::Exception
    void StoreObjectToStream(cpo::uno::Reference<css::io::XOutputStream> const& xOutStream,
                             osl::ResettableMutexGuard& rGuard);
#endif
    /// @throws cpo::uno::Exception
    void InsertVisualCache_Impl(
            const cpo::uno::Reference< css::io::XStream >& xTargetStream,
            const cpo::uno::Reference< css::io::XStream >& xCachedVisualRepresentation,
            osl::ResettableMutexGuard& rGuard);

    /// @throws cpo::uno::Exception
    void RemoveVisualCache_Impl( const cpo::uno::Reference< css::io::XStream >& xTargetStream );

    void SetVisReplInStream( bool bExists );
    bool HasVisReplInStream();

    /// @throws cpo::uno::Exception
    css::embed::VisualRepresentation GetVisualRepresentationInNativeFormat_Impl(
                    const cpo::uno::Reference< css::io::XStream >& xCachedVisRepr );

    cpo::uno::Reference< css::io::XStream > TryToRetrieveCachedVisualRepresentation_Impl(
                    const cpo::uno::Reference< css::io::XStream >& xStream,
                    osl::ResettableMutexGuard& rGuard,
                    bool bAllowRepair50 = false )
        noexcept;
#ifdef _WIN32
    bool SaveObject_Impl();
    bool OnShowWindow_Impl( bool bShow );
    void CreateOleComponent_Impl( rtl::Reference<OleComponent> const & pOleComponent = {} );
    void CreateOleComponentAndLoad_Impl( rtl::Reference<OleComponent> const & pOleComponent = {} );
    /// Creates the OLE component of a loaded object from its stream. Leaves none if that fails.
    void LoadOleComponent_Impl( osl::ResettableMutexGuard& rGuard );
    void CreateOleComponentFromClipboard_Impl( OleComponent* pOleComponent = nullptr );
    OUString CreateTempURLEmpty_Impl();
    OUString GetTempURL_Impl();
    void SetObjectIsLink_Impl( bool bIsLink ) { m_bIsLink = bIsLink; }
#endif

    // the following 4 methods are related to switch to wrapping mode
    void MoveListeners();
    cpo::uno::Reference< css::embed::XStorage > CreateTemporarySubstorage( OUString& o_aStorageName );
    OUString MoveToTemporarySubstream();
    bool TryToConvertToOOo( const cpo::uno::Reference< css::io::XStream >& xStream );

public:
    // in case a new object must be created the class ID must be specified
    OleEmbeddedObject( cpo::uno::Reference< cpo::uno::XComponentContext > xContext,
                        const cpo::uno::Sequence< sal_Int8 >& aClassID,
                        OUString  aClassName );

    // in case object will be loaded from a persistent entry or from a file the class ID will be detected on loading
    // factory can do it for OOo objects, but for OLE objects OS dependent code is required
    OleEmbeddedObject( cpo::uno::Reference< cpo::uno::XComponentContext > xContext,
                        bool bLink );
#ifdef _WIN32
    // this constructor let object be initialized from clipboard
    OleEmbeddedObject( const cpo::uno::Reference< cpo::uno::XComponentContext >& xContext );
#endif

    virtual ~OleEmbeddedObject() override;

#ifdef _WIN32
    static void OnIconChanged_Impl();
    void OnViewChanged_Impl();
    void OnClosed_Impl();
#endif

// XEmbeddedObject

    virtual void changeState( sal_Int32 nNewState ) override;

    virtual cpo::uno::Sequence< sal_Int32 > getReachableStates() override;

    virtual sal_Int32 getCurrentState() override;

    virtual void doVerb( sal_Int32 nVerbID ) override;

    virtual cpo::uno::Sequence< css::embed::VerbDescriptor > getSupportedVerbs() override;

    virtual void setClientSite(
                const cpo::uno::Reference< css::embed::XEmbeddedClient >& xClient ) override;

    virtual cpo::uno::Reference< css::embed::XEmbeddedClient > getClientSite() override;

    virtual void update() override;

    virtual void setUpdateMode( sal_Int32 nMode ) override;

    virtual sal_Int64 getStatus( sal_Int64 nAspect ) override;

    virtual void setContainerName( const OUString& sName ) override;


// XVisualObject

    virtual void setVisualAreaSize( sal_Int64 nAspect, const css::awt::Size& aSize ) override;

    virtual css::awt::Size getVisualAreaSize( sal_Int64 nAspect ) override;

    virtual css::embed::VisualRepresentation getPreferredVisualRepresentation( ::sal_Int64 nAspect ) override;

    virtual sal_Int32 getMapUnit( sal_Int64 nAspect ) override;


// XEmbedPersist

    virtual void setPersistentEntry(
                    const cpo::uno::Reference< css::embed::XStorage >& xStorage,
                    const OUString& sEntName,
                    sal_Int32 nEntryConnectionMode,
                    const cpo::uno::Sequence< css::beans::PropertyValue >& lArguments,
                    const cpo::uno::Sequence< css::beans::PropertyValue >& lObjArgs ) override;

    virtual void storeToEntry( const cpo::uno::Reference< css::embed::XStorage >& xStorage, const OUString& sEntName, const cpo::uno::Sequence< css::beans::PropertyValue >& lArguments, const cpo::uno::Sequence< css::beans::PropertyValue >& lObjArgs ) override;

    virtual void storeAsEntry(
                const cpo::uno::Reference< css::embed::XStorage >& xStorage,
                const OUString& sEntName,
                const cpo::uno::Sequence< css::beans::PropertyValue >& lArguments,
                const cpo::uno::Sequence< css::beans::PropertyValue >& lObjArgs ) override;

    virtual void saveCompleted( bool bUseNew ) override;

    virtual bool hasEntry() override;

    virtual OUString getEntryName() override;

// XLinkageSupport

    virtual void breakLink( const cpo::uno::Reference< css::embed::XStorage >& xStorage,
                                     const OUString& sEntName ) override;

    virtual bool isLink() override;

    virtual OUString getLinkURL() override;

// XCommonEmbedPersist
    virtual void storeOwn() override;

    virtual bool isReadonly() override;

    virtual void reload(
                const cpo::uno::Sequence< css::beans::PropertyValue >& lArguments,
                const cpo::uno::Sequence< css::beans::PropertyValue >& lObjArgs ) override;

// XClassifiedObject

    virtual cpo::uno::Sequence< sal_Int8 > getClassID() override;

    virtual OUString getClassName() override;

    virtual void setClassInfo(
                const cpo::uno::Sequence< sal_Int8 >& aClassID, const OUString& aClassName ) override;

// XStateChangeBroadcaster
    virtual void addStateChangeListener( const cpo::uno::Reference< css::embed::XStateChangeListener >& xListener ) override;
    virtual void removeStateChangeListener( const cpo::uno::Reference< css::embed::XStateChangeListener >& xListener ) override;


// XComponentSupplier

    virtual cpo::uno::Reference< css::util::XCloseable > getComponent() override;

// XCloseable

    virtual void close( bool DeliverOwnership ) override;

    virtual void addCloseListener(
                const cpo::uno::Reference< css::util::XCloseListener >& Listener ) override;

    virtual void removeCloseListener(
                const cpo::uno::Reference< css::util::XCloseListener >& Listener ) override;

// XEventBroadcaster
    virtual void addEventListener(
                const cpo::uno::Reference< css::document::XEventListener >& Listener ) override;

    virtual void removeEventListener(
                const cpo::uno::Reference< css::document::XEventListener >& Listener ) override;

// XInplaceObject ( only for wrapping scenario here )

    virtual void setObjectRectangles( const css::awt::Rectangle& aPosRect,
                                          const css::awt::Rectangle& aClipRect ) override;

    virtual void enableModeless( bool bEnable ) override;

    virtual void translateAccelerators(
                    const cpo::uno::Sequence< css::awt::KeyEvent >& aKeys ) override;

    // XChild ( only for wrapping scenario here )
    virtual cpo::uno::Reference< cpo::uno::XInterface > getParent(  ) override;
    virtual void setParent( const cpo::uno::Reference< cpo::uno::XInterface >& Parent ) override;

    // XActiveDataStreamer
    void setStream(const cpo::uno::Reference<css::io::XStream>& xStream) override;
    cpo::uno::Reference<css::io::XStream> getStream() override;

    // XInitialization
    void initialize(const cpo::uno::Sequence<cpo::uno::Any>& rArguments) override;

    // XServiceInfo
    OUString getImplementationName() override;
    bool supportsService( const OUString& ServiceName ) override;
    cpo::uno::Sequence< OUString > getSupportedServiceNames() override;

private:
    css::awt::Size getVisualAreaSize_impl(sal_Int64 nAspect, osl::ResettableMutexGuard& guard);
};

namespace
{
#if defined(_WIN32)
template <class Proc> auto ExecUnlocked(Proc proc, osl::ResettableMutexGuard& guard)
{
    osl::ResettableMutexGuardScopedReleaser area(guard);
    return proc();
}
#endif
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
