/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <test/bootstrapfixture.hxx>

#include <com/sun/star/awt/XControl.hpp>
#include <com/sun/star/awt/XControlModel.hpp>
#include <com/sun/star/lang/XComponent.hpp>
#include <com/sun/star/lang/XMultiComponentFactory.hpp>
#include <cpo/uno/Reference.hxx>
#include <cpo/uno/Sequence.hxx>

#include <toolkit/helper/vclunohelper.hxx>

#include <vector>

using namespace css;
using namespace css::awt;
using namespace cpo::uno;

namespace
{
class VCLUnoHelperTest : public test::BootstrapFixture
{
protected:
    Reference<XControlModel> createModel()
    {
        Reference<lang::XMultiComponentFactory> xFactory(m_xContext->getServiceManager(),
                                                         UNO_SET_THROW);
        Reference<XControlModel> xModel(
            xFactory->createInstanceWithContext(u"com.sun.star.awt.UnoControlCheckBoxModel"_ustr,
                                                m_xContext),
            UNO_QUERY_THROW);
        m_aComponents.emplace_back(xModel, UNO_QUERY_THROW);
        return xModel;
    }

    Reference<XControl> createControl(const Reference<XControlModel>& xModel)
    {
        Reference<lang::XMultiComponentFactory> xFactory(m_xContext->getServiceManager(),
                                                         UNO_SET_THROW);
        Reference<XControl> xControl(xFactory->createInstanceWithContext(
                                         u"com.sun.star.awt.UnoControlCheckBox"_ustr, m_xContext),
                                     UNO_QUERY_THROW);
        if (xModel.is())
            xControl->setModel(xModel);
        m_aComponents.emplace(m_aComponents.begin(), xControl, UNO_QUERY_THROW);
        return xControl;
    }

public:
    void tearDown() override
    {
        // The controls come first, so they go before their models.
        for (const Reference<lang::XComponent>& xComponent : m_aComponents)
            xComponent->dispose();
        m_aComponents.clear();
        test::BootstrapFixture::tearDown();
    }

private:
    std::vector<Reference<lang::XComponent>> m_aComponents;
};

CPPUNIT_TEST_FIXTURE(VCLUnoHelperTest, testGetControlsOfModels)
{
    Reference<XControlModel> xFirst = createModel();
    Reference<XControlModel> xSecond = createModel();
    Reference<XControlModel> xThird = createModel();
    Reference<XControlModel> xOther = createModel();

    // The controls of the container, in the order of their creation, which is not the tab
    // order. The second model has no control, the first model has two, one control belongs to a
    // model that is not asked for, one control has no model, and one entry is empty.
    Reference<XControl> xThirdControl = createControl(xThird);
    Reference<XControl> xOtherControl = createControl(xOther);
    Reference<XControl> xModellessControl = createControl(Reference<XControlModel>());
    Reference<XControl> xFirstControl = createControl(xFirst);
    Reference<XControl> xFirstControl2 = createControl(xFirst);
    const Sequence<Reference<XControl>> aControls{ xThirdControl,     xOtherControl,
                                                   xModellessControl, Reference<XControl>(),
                                                   xFirstControl,     xFirstControl2 };

    // The controls follow the order of the models. Only the models that have a control
    // contribute an entry.
    Sequence<Reference<XControl>> aResult
        = VCLUnoHelper::GetControlsOfModels(aControls, { xFirst, xSecond, xThird });
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aResult.getLength());
    CPPUNIT_ASSERT_EQUAL(xFirstControl, aResult[0]);
    CPPUNIT_ASSERT_EQUAL(xThirdControl, aResult[1]);

    // Each control is taken once: the models equal to the first one take its controls in their
    // order.
    aResult = VCLUnoHelper::GetControlsOfModels(aControls, { xFirst, xThird, xFirst, xFirst });
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), aResult.getLength());
    CPPUNIT_ASSERT_EQUAL(xFirstControl, aResult[0]);
    CPPUNIT_ASSERT_EQUAL(xThirdControl, aResult[1]);
    CPPUNIT_ASSERT_EQUAL(xFirstControl2, aResult[2]);

    // Only the models that are set take a control, also when a control has no model.
    aResult = VCLUnoHelper::GetControlsOfModels(aControls, { Reference<XControlModel>(), xThird });
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), aResult.getLength());
    CPPUNIT_ASSERT_EQUAL(xThirdControl, aResult[0]);

    CPPUNIT_ASSERT_EQUAL(sal_Int32(0),
                         VCLUnoHelper::GetControlsOfModels(aControls, {}).getLength());
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
