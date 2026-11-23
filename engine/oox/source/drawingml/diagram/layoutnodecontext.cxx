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

#include "layoutnodecontext.hxx"

#include <oox/helper/attributelist.hxx>
#include <oox/drawingml/shapecontext.hxx>
#include <drawingml/customshapeproperties.hxx>
#include "constraintlistcontext.hxx"
#include "rulelistcontext.hxx"
#include <oox/token/namespaces.hxx>
#include <oox/token/tokens.hxx>
#include <sal/log.hxx>
#include <sax/fastattribs.hxx>
#include <cmath>
#include <utility>

using namespace ::oox::core;

namespace oox::drawingml {

namespace
{
// Reads the shape of a layout node, the adjustment list of that shape included. A Diagram states
// each adjustment as a part of one, where a shape of its own states them in 100/1000th.
class DiagramShapeContext final : public ShapeContext
{
public:
    DiagramShapeContext(::oox::core::ContextHandler2Helper const& rParent,
                        const ShapePtr& rShapePtr)
        : ShapeContext(rParent, ShapePtr(), rShapePtr)
        , mpShape(rShapePtr)
    {
    }

    ::oox::core::ContextHandlerRef onCreateContext(sal_Int32 nElement,
                                                   const AttributeList& rAttribs) override
    {
        switch (nElement)
        {
            case DGM_TOKEN(adjLst):
                return this;
            case DGM_TOKEN(adj):
            {
                const sal_Int32 nIndex(rAttribs.getInteger(XML_idx, 1));
                double fValue(rAttribs.getDouble(XML_val, 0.0));
                // An angle is stated in degrees, "adj idx 1 val 270" on Segmented_Cycle's pie,
                // and the preset takes it in 60000ths of a degree, 16200000 there, as the
                // drawing of the file writes it. A part of one is stated as such, 0.5, and the
                // preset takes it in parts of a hundred thousand.
                const CustomShapeProperties::AdjustmentKind eKind(
                    CustomShapeProperties::getAdjustmentKind(
                        mpShape->getCustomShapeProperties()->getShapePresetType(), nIndex));
                // a start or an end angle may be stated below 0, -40 on the arc of
                // Half_Circle_Organization_Chart, and the preset pins it to 0: we take the same
                // angle on the turn, 320
                if (eKind == CustomShapeProperties::AdjustmentKind::TurnAngle)
                {
                    fValue = std::fmod(fValue, 360.0);
                    if (fValue < 0.0)
                        fValue += 360.0;
                }
                const bool bAngle(eKind != CustomShapeProperties::AdjustmentKind::Part);
                const sal_Int32 nScaled(
                    static_cast<sal_Int32>(fValue * (bAngle ? 60000.0 : 100000.0)));
                mpShape->getCustomShapeProperties()->getAdjustmentGuideList().push_back(
                    { "adj" + OUString::number(nIndex),
                                      OUString::number(nScaled) });
                return nullptr;
            }
            default:
                break;
        }

        return ShapeContext::onCreateContext(nElement, rAttribs);
    }

private:
    ShapePtr mpShape;
};
}


namespace {

class IfContext
    : public LayoutNodeContext
{
public:
    IfContext( SmartArtDiagram& rDgm, ContextHandler2Helper const & rParent,
               const AttributeList& rAttribs,
               const ConditionAtomPtr& pAtom )
        : LayoutNodeContext( rDgm, rParent, rAttribs, pAtom )
    {}
};

class AlgorithmContext
    : public ContextHandler2
{
public:
    AlgorithmContext( ContextHandler2Helper const & rParent, const AttributeList& rAttribs, const AlgAtomPtr & pNode )
        : ContextHandler2( rParent )
        , mnRevision( 0 )
        , mpNode( pNode )
        {
            mnRevision = rAttribs.getInteger( XML_rev, 0 );
            pNode->setType(rAttribs.getToken(XML_type, 0));
        }

    virtual ContextHandlerRef
    onCreateContext( ::sal_Int32 aElement,
                     const AttributeList& rAttribs ) override
        {
            switch( aElement )
            {
                case DGM_TOKEN( param ):
                {
                    sal_Int32 nType = rAttribs.getToken(XML_type, 0);
                    switch (nType)
                    {
                        case XML_ar:
                            mpNode->setAspectRatio(rAttribs.getDouble(XML_val, 0));
                            break;
                        case XML_srcNode:
                        case XML_dstNode:
                        case XML_pyraAcctBkgdNode:
                        case XML_pyraAcctTxNode:
                        case XML_pyraLvlNode:
                            mpNode->addNamedParam(nType, rAttribs.getStringDefaulted(XML_val));
                            break;
                        case XML_begPts:
                        case XML_endPts:
                        {
                            // a list of points, "midR bCtr": the first is the value, the whole
                            // list is kept as well
                            const OUString aPoints(rAttribs.getStringDefaulted(XML_val).trim());
                            const sal_Int32 nSpace(aPoints.indexOf(' '));
                            mpNode->addParam(nType, AttributeConversion::decodeToken(
                                                        nSpace < 0 ? aPoints
                                                                   : aPoints.copy(0, nSpace)));
                            mpNode->addNamedParam(nType, aPoints);
                            break;
                        }
                        default:
                        {
                            // The value is a token where it is one, 1D is the token numbered 0,
                            // and a number otherwise.
                            const sal_Int32 nValTok = rAttribs.getToken(XML_val, XML_TOKEN_INVALID);
                            mpNode->addParam(nType, nValTok != XML_TOKEN_INVALID
                                                        ? nValTok
                                                        : rAttribs.getInteger(XML_val, 0));
                            break;
                        }
                    }
                    break;
                }
                default:
                    break;
            }

            return this;
        }

private:
    sal_Int32  mnRevision;
    AlgAtomPtr mpNode;
};

class ChooseContext
    : public ContextHandler2
{
public:
    ChooseContext( SmartArtDiagram& rDgm, ContextHandler2Helper const & rParent, const AttributeList& rAttribs, LayoutAtomPtr pNode )
        : ContextHandler2( rParent )
        , mpNode(std::move( pNode ))
        , mrDgm(rDgm)
        {
            msName = rAttribs.getStringDefaulted( XML_name );
        }

    virtual ContextHandlerRef
    onCreateContext( ::sal_Int32 aElement,
                     const AttributeList& rAttribs ) override
        {
            switch( aElement )
            {
            case DGM_TOKEN( if ):
            {
                // CT_When
                ConditionAtomPtr pNode = std::make_shared<ConditionAtom>(mpNode->getLayoutNode(), false, rAttribs.getFastAttributeList());
                LayoutAtom::connect(mpNode, pNode);
                return new IfContext( mrDgm, *this, rAttribs, pNode );
            }
            case DGM_TOKEN( else ):
            {
                // CT_Otherwise
                ConditionAtomPtr pNode = std::make_shared<ConditionAtom>(mpNode->getLayoutNode(), true, rAttribs.getFastAttributeList());
                LayoutAtom::connect(mpNode, pNode);
                return new IfContext( mrDgm, *this, rAttribs, pNode );
            }
            default:
                break;
            }

            return this;
        }
private:
    OUString msName;
    LayoutAtomPtr mpNode;
    SmartArtDiagram& mrDgm;
};

class ForEachContext
    : public LayoutNodeContext
{
public:
    ForEachContext( SmartArtDiagram& rDgm, ContextHandler2Helper const & rParent, const AttributeList& rAttribs, const ForEachAtomPtr& pAtom )
        : LayoutNodeContext( rDgm, rParent, rAttribs, pAtom )
        {
            pAtom->setRef(rAttribs.getStringDefaulted(XML_ref));
            pAtom->iterator().loadFromXAttr( rAttribs.getFastAttributeList() );

            LayoutAtomMap& rLayoutAtomMap = getDiagram().getLayout()->getLayoutAtomMap();
            rLayoutAtomMap[pAtom->getName()] = pAtom;
        }
};

// CT_LayoutVariablePropertySet
class LayoutVariablePropertySetContext
    : public ContextHandler2
{
public:
    LayoutVariablePropertySetContext( ContextHandler2Helper const & rParent, LayoutNode::VarMap & aVar )
        : ContextHandler2( rParent )
        , mVariables( aVar )
        {
        }

    virtual ContextHandlerRef onCreateContext( ::sal_Int32 aElement, const AttributeList& rAttribs ) override
        {
            mVariables[ getBaseToken(aElement) ] = rAttribs.getStringDefaulted( XML_val );
            return this;
        }
private:
    LayoutNode::VarMap & mVariables;
};

}

// CT_LayoutNode
LayoutNodeContext::LayoutNodeContext( SmartArtDiagram& rDgm, ContextHandler2Helper const & rParent,
                                      const AttributeList& rAttribs,
                                      const LayoutAtomPtr& pAtom )
    : ContextHandler2( rParent )
    , mpNode( pAtom )
    , mrDgm(rDgm)
{
    assert( pAtom && "Node must NOT be NULL" );
    mpNode->setName( rAttribs.getStringDefaulted( XML_name ) );
}

LayoutNodeContext::~LayoutNodeContext()
{
}

ContextHandlerRef
LayoutNodeContext::onCreateContext( ::sal_Int32 aElement,
                                    const AttributeList& rAttribs )
{
    switch( aElement )
    {
    case DGM_TOKEN( layoutNode ):
    {
        LayoutNodePtr pNode = std::make_shared<LayoutNode>();
        LayoutAtom::connect(mpNode, pNode);

        if (rAttribs.hasAttribute(XML_chOrder))
        {
            pNode->setChildOrder(rAttribs.getToken(XML_chOrder, XML_b));
        }
        else
        {
            for (LayoutAtomPtr pAtom = mpNode; pAtom; pAtom = pAtom->getParent())
            {
                auto pLayoutNode = dynamic_cast<LayoutNode*>(pAtom.get());
                if (pLayoutNode)
                {
                    pNode->setChildOrder(pLayoutNode->getChildOrder());
                    break;
                }
            }
        }

        pNode->setMoveWith( rAttribs.getStringDefaulted( XML_moveWith ) );
        pNode->setStyleLabel( rAttribs.getStringDefaulted( XML_styleLbl ) );
        return new LayoutNodeContext( getDiagram(), *this, rAttribs, pNode );
    }
    case DGM_TOKEN( shape ):
    {
        ShapePtr pShape;

        if( rAttribs.hasAttribute( XML_type ) )
        {
            pShape = std::make_shared<Shape>(u"com.sun.star.drawing.CustomShape"_ustr);
            const sal_Int32 nType(rAttribs.getToken( XML_type, XML_obj ));
            if (!rAttribs.getBool(XML_hideGeom, false))
            {
                pShape->setSubType( nType );
                pShape->getCustomShapeProperties()->setShapePresetType( nType );
            }
            else
                pShape->getCustomShapeProperties()->setHiddenPresetType(nType);
        }
        else
        {
            pShape = std::make_shared<Shape>(u"com.sun.star.drawing.GroupShape"_ustr);
        }

        pShape->setDiagramRotation(rAttribs.getInteger(XML_rot, 0) * PER_DEGREE);

        pShape->setZOrderOff(rAttribs.getInteger(XML_zOrderOff, 0));

        ShapeAtomPtr pAtom = std::make_shared<ShapeAtom>(mpNode->getLayoutNode(), pShape);
        LayoutAtom::connect(mpNode, pAtom);
        return new DiagramShapeContext( *this, pShape );
    }
    case DGM_TOKEN( extLst ):
        return nullptr;
    case DGM_TOKEN( alg ):
    {
        // CT_Algorithm
        AlgAtomPtr pAtom = std::make_shared<AlgAtom>(mpNode->getLayoutNode());
        LayoutAtom::connect(mpNode, pAtom);
        return new AlgorithmContext( *this, rAttribs, pAtom );
    }
    case DGM_TOKEN( choose ):
    {
        // CT_Choose
        LayoutAtomPtr pAtom = std::make_shared<ChooseAtom>(mpNode->getLayoutNode());
        LayoutAtom::connect(mpNode, pAtom);
        return new ChooseContext( getDiagram(), *this, rAttribs, std::move(pAtom) );
    }
    case DGM_TOKEN( forEach ):
    {
        // CT_ForEach
        ForEachAtomPtr pAtom = std::make_shared<ForEachAtom>(mpNode->getLayoutNode(), rAttribs.getFastAttributeList());
        LayoutAtom::connect(mpNode, pAtom);
        return new ForEachContext( getDiagram(), *this, rAttribs, pAtom );
    }
    case DGM_TOKEN( constrLst ):
        // CT_Constraints
        return new ConstraintListContext( *this, mpNode );
    case DGM_TOKEN( presOf ):
    {
        // CT_PresentationOf: defines the data Points that the shape of this layout node represents. The
        // point type says whether those are nodes or one of the two transition Points, so a
        // layout node that carries it represents a data Point and one that does not is a container
        IteratorAttr aIterator;
        aIterator.loadFromXAttr(rAttribs.getFastAttributeList());

        LayoutNodePtr pNode(std::dynamic_pointer_cast<LayoutNode>(mpNode));

        if (pNode)
            pNode->setPresentationOf(aIterator);

        break;
    }
    case DGM_TOKEN( ruleLst ):
        // CT_Rules
        return new RuleListContext( *this, mpNode );
    case DGM_TOKEN( varLst ):
    {
        LayoutNodePtr pNode(std::dynamic_pointer_cast<LayoutNode>(mpNode));
        if( pNode )
        {
            return new LayoutVariablePropertySetContext( *this, pNode->variables() );
        }
        else
        {
            SAL_WARN("oox",  "OOX: encountered a varLst in a non layoutNode context" );
        }
        break;
    }
    default:
        break;
    }

    return this;
}

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
