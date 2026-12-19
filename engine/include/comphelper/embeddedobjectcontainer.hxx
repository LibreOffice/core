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
#ifndef INCLUDED_COMPHELPER_EMBEDDEDOBJECTCONTAINER_HXX
#define INCLUDED_COMPHELPER_EMBEDDEDOBJECTCONTAINER_HXX

#include <comphelper/comphelperdllapi.h>

#include <rtl/ustring.hxx>
#include <memory>
#include <optional>

namespace com::sun::star::beans { struct PropertyValue; }
namespace com::sun::star::embed { class XEmbeddedObject; }
namespace com::sun::star::embed { class XStorage; }
namespace com::sun::star::io { class XInputStream; }
namespace com::sun::star::task { class XInteractionHandler; }
namespace cpo::uno { class XInterface; }
namespace cpo::uno { template <class E> class Sequence; }
namespace cpo::uno { template <class interface_type> class Reference; }

namespace comphelper
{
    class EmbeddedObjectContainer;

    /** Helper interface to give access to some common object which replace the SfxObjectShell
    */
    class SAL_NO_VTABLE SAL_DLLPUBLIC_RTTI IEmbeddedHelper
    {
    public:
        virtual EmbeddedObjectContainer& getEmbeddedObjectContainer() const = 0;
        virtual cpo::uno::Reference < css::embed::XStorage > getStorage() const = 0;
        virtual cpo::uno::Reference< css::task::XInteractionHandler > getInteractionHandler() const = 0;
        virtual bool isEnableSetModified() const = 0;
        virtual OUString getDocumentBaseURL() const = 0;

    protected:
        ~IEmbeddedHelper() {}
    };

struct EmbedImpl;
class COMPHELPER_DLLPUBLIC EmbeddedObjectContainer
{
    std::unique_ptr<EmbedImpl>  pImpl;

    cpo::uno::Reference < css::embed::XEmbeddedObject > Get_Impl( const OUString&,
            const cpo::uno::Reference < css::embed::XEmbeddedObject >& xCopy,
            OUString const* pBaseURL);

public:
    // add an embedded object to the container storage
    bool StoreEmbeddedObject(
        const cpo::uno::Reference<css::embed::XEmbeddedObject>& xObj,
        OUString& rName,
        bool bCopy,
        const OUString& rSrcShellID,
        const OUString& rDestShellID );

    // add an embedded object that has been imported from the container storage - should only be called by filters!
    void                AddEmbeddedObject( const cpo::uno::Reference < css::embed::XEmbeddedObject >&, const OUString& rName );

                        EmbeddedObjectContainer();
                        EmbeddedObjectContainer( const cpo::uno::Reference < css::embed::XStorage >& );
                        EmbeddedObjectContainer( const cpo::uno::Reference < css::embed::XStorage >&,
                                                 const cpo::uno::Reference < cpo::uno::XInterface >& );
                        ~EmbeddedObjectContainer();

    void                SwitchPersistence( const cpo::uno::Reference < css::embed::XStorage >& );
    bool                CommitImageSubStorage();
    void                ReleaseImageSubStorage();

    OUString        CreateUniqueObjectName();

    // get a list of object names that have been added so far
    cpo::uno::Sequence < OUString > GetObjectNames() const;

    // check for existence of objects at all
    bool            HasEmbeddedObjects() const;

    // check existence of an object - either by identity or by name
    bool            HasEmbeddedObject( const OUString& );
    bool            HasEmbeddedObject( const cpo::uno::Reference < css::embed::XEmbeddedObject >& ) const;
    bool            HasInstantiatedEmbeddedObject( const OUString& rName );

    // get the object name of an object - this is the persist name if the object has persistence
    OUString        GetEmbeddedObjectName( const cpo::uno::Reference < css::embed::XEmbeddedObject >& ) const;

    // retrieve an embedded object by name that either has been added already or is available in the container storage
    cpo::uno::Reference<css::embed::XEmbeddedObject> GetEmbeddedObject(const OUString& rName, OUString const* pBaseURL = nullptr);

    // create an object from a ClassId
    cpo::uno::Reference < css::embed::XEmbeddedObject > CreateEmbeddedObject(
                        const cpo::uno::Sequence < sal_Int8 >& rClassId,
                        OUString& rNewName,
                        std::optional<OUString> oDefaultParentBaseURL = std::nullopt );

    // insert an embedded object into the container - objects persistent representation will be added to the storage
    bool            InsertEmbeddedObject(
                        const cpo::uno::Reference < css::embed::XEmbeddedObject >& xObj,
                        OUString& rName,
                        OUString const* pTargetShellID = nullptr);

    // load an embedded object from a MediaDescriptor and insert it into the container
    // a new object will be created from the new content and returned
    cpo::uno::Reference < css::embed::XEmbeddedObject > InsertEmbeddedObject(
                        const cpo::uno::Sequence < css::beans::PropertyValue >& aMedium,
                        OUString& rName,
                        OUString const* pBaseURL = nullptr);

    // create an embedded link based on a MediaDescriptor and insert it into the container
    // a new object will be created from the new content and returned
    cpo::uno::Reference < css::embed::XEmbeddedObject > InsertEmbeddedLink(
                        const cpo::uno::Sequence < css::beans::PropertyValue >& aMedium,
                        OUString& rNewName);

    // create an object from a stream that contains its persistent representation and insert it as usual (usually called from clipboard)
    // a new object will be created from the new content and returned
    cpo::uno::Reference < css::embed::XEmbeddedObject > InsertEmbeddedObject(
                        const cpo::uno::Reference < css::io::XInputStream >& xStm,
                        OUString& rNewName);

    // copy an embedded object into the storage, open the new copy and return it
    cpo::uno::Reference <css::embed::XEmbeddedObject> CopyAndGetEmbeddedObject(
        EmbeddedObjectContainer& rSrc, const cpo::uno::Reference <css::embed::XEmbeddedObject>& xObj, OUString& rName,
        const OUString& rSrcShellID, const OUString& rDestShellID );

    // remove an embedded object from the container and from the storage; if object can't be closed
    // #i119941, bKeepToTempStorage: use to specify whether store the removed object to temporary storage+
    void            RemoveEmbeddedObject( const OUString& rName, bool bKeepToTempStorage = true);
    bool            RemoveEmbeddedObject(
                        const cpo::uno::Reference < css::embed::XEmbeddedObject >& xObj,
                        bool bKeepToTempStorage = true);

    // close and remove an embedded object from the container without removing it from the storage
    void            CloseEmbeddedObject( const cpo::uno::Reference < css::embed::XEmbeddedObject >& xObj );

    // move an embedded object to another container (keep the persistent name)
    bool            MoveEmbeddedObject( const OUString& rName, EmbeddedObjectContainer& );

    // get the stored graphical representation for the object
    cpo::uno::Reference < css::io::XInputStream > GetGraphicStream(
                    const cpo::uno::Reference < css::embed::XEmbeddedObject >&,
                    OUString* pMediaType=nullptr );

    // get the stored graphical representation by the object name
    cpo::uno::Reference < css::io::XInputStream > GetGraphicStream( const OUString& aName, OUString* pMediaType=nullptr );

    // add a graphical representation for an object
    bool            InsertGraphicStream(
                    const cpo::uno::Reference < css::io::XInputStream >& rStream,
                    const OUString& rObjectName, const OUString& rMediaType );

    // try to add a graphical representation for an object in optimized way ( might fail )
    bool            InsertGraphicStreamDirectly(
                    const cpo::uno::Reference < css::io::XInputStream >& rStream,
                    const OUString& rObjectName,
                    const OUString& rMediaType );

    // remove a graphical representation for an object
    void            RemoveGraphicStream( const OUString& rObjectName );

    // copy the graphical representation from different container
    bool            TryToCopyGraphReplacement( EmbeddedObjectContainer& rSrc,
                                                    const OUString& aOrigName,
                                                    const OUString& aTargetName );

    void            CloseEmbeddedObjects();
    bool            StoreChildren(bool _bOasisFormat,bool _bObjectsOnly);
    bool            StoreAsChildren( bool _bOasisFormat
                                        ,bool _bCreateEmbedded
                                        ,bool _bAutoSaveEvent
                                        ,const cpo::uno::Reference < css::embed::XStorage >& _xStorage);

    static cpo::uno::Reference< css::io::XInputStream > GetGraphicReplacementStream(
                                            sal_Int64 nViewAspect,
                                            const cpo::uno::Reference < css::embed::XEmbeddedObject >&,
                                            OUString* pMediaType );

    /** call setPersistentEntry for each embedded object in the container
    *
    * @param _xStorage The storage where to store the objects.
    * @param _bClearModifiedFlag If <TRUE/> then the modified flag will be set to <FALSE/> otherwise nothing happen.
    * @return <FALSE/> if no error occurred, otherwise <TRUE/>.
    */
    bool             SetPersistentEntries(
                        const cpo::uno::Reference< css::embed::XStorage >& _xStorage,
                        bool _bClearModifiedFlag = true);

    // if DisableActiveContent configuration option is set, this always returns false. In an embedded
    // document whose containing document has an AllowLinkUpdate property, it returns that property.
    bool getUserAllowsLinkUpdate() const;

    // if DisableActiveContent configuration option is set, this has no effect
    void setUserAllowsLinkUpdate(bool bNew);

    // From now on, link updates are refused (getUserAllowsLinkUpdate returns false, and
    // setUserAllowsLinkUpdate has no effect):
    void refuseLinkUpdates();
};

// The AllowLinkUpdate property of rxDocument, if it has one.
COMPHELPER_DLLPUBLIC std::optional<bool>
getDocumentAllowsLinkUpdate(const cpo::uno::Reference<cpo::uno::XInterface>& rxDocument);

}

#endif

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
