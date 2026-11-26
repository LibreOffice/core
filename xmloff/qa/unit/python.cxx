/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include <test/unoapi_test.hxx>

#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/frame/XTransientDocumentsDocumentContentFactory.hpp>
#include <com/sun/star/script/browse/XBrowseNode.hpp>
#include <com/sun/star/script/provider/XScriptProvider.hpp>
#include <com/sun/star/text/XTextDocument.hpp>

namespace
{
class XmloffPythonTest : public UnoApiTest
{
public:
    XmloffPythonTest()
        : UnoApiTest(u"/xmloff/qa/unit/data/"_ustr)
    {
    }

private:
    void checkDocumentMacros();

    void testLoadDocument();
    void testRoundtrip();

    CPPUNIT_TEST_SUITE(XmloffPythonTest);
    CPPUNIT_TEST(testLoadDocument);
    CPPUNIT_TEST(testRoundtrip);
    CPPUNIT_TEST_SUITE_END();
};

void XmloffPythonTest::checkDocumentMacros()
{
    css::uno::Reference<css::frame::XModel> xModel(mxComponent, css::uno::UNO_QUERY_THROW);

    // Get the content URL for the document
    css::uno::Reference<css::frame::XTransientDocumentsDocumentContentFactory> xFactory(
        m_xFactory->createInstanceWithContext(
            "com.sun.star.frame.TransientDocumentsDocumentContentFactory", m_xContext),
        css::uno::UNO_QUERY_THROW);
    OUString sContentIdentifier
        = xFactory->createDocumentContent(xModel)->getIdentifier()->getContentIdentifier();

    css::uno::Sequence<css::uno::Any> aArgs = { css::uno::Any(sContentIdentifier) };

    // Get the Python script provider for the document
    css::uno::Reference<css::script::browse::XBrowseNode> xRoot(
        m_xFactory->createInstanceWithArgumentsAndContext(
            "com.sun.star.script.provider.ScriptProviderForPython", aArgs, m_xContext),
        css::uno::UNO_QUERY_THROW);

    // There should be two children called “Library1” and “Library2”
    css::uno::Sequence<css::uno::Reference<css::script::browse::XBrowseNode>> aChildren
        = xRoot->getChildNodes();

    std::sort(aChildren.getArray(), aChildren.getArray() + aChildren.getLength(),
              [](const css::uno::Reference<css::script::browse::XBrowseNode>& xNodeA,
                 const css::uno::Reference<css::script::browse::XBrowseNode>& xNodeB) {
                  return xNodeA->getName() < xNodeB->getName();
              });

    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aChildren.getLength());
    CPPUNIT_ASSERT_EQUAL(u"Library1"_ustr, aChildren[0]->getName());
    CPPUNIT_ASSERT_EQUAL(u"Library2"_ustr, aChildren[1]->getName());

    css::uno::Reference<css::script::provider::XScriptProvider> xProvider(
        xRoot, css::uno::UNO_QUERY_THROW);

    // Run both of the macros
    for (const auto& xNode : aChildren)
    {
        css::uno::Sequence<css::uno::Reference<css::script::browse::XBrowseNode>> xMacros
            = xNode->getChildNodes();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xMacros.getLength());

        css::uno::Reference<css::beans::XPropertySet> xProp(xMacros[0], css::uno::UNO_QUERY_THROW);
        OUString sUri;
        CPPUNIT_ASSERT(xProp->getPropertyValue("URI") >>= sUri);

        css::uno::Sequence<sal_Int16> aOutParamIndex;
        css::uno::Sequence<css::uno::Any> aOutParam;

        css::uno::Reference<css::script::provider::XScript> xScript = xProvider->getScript(sUri);
        xScript->invoke(css::uno::Sequence<css::uno::Any>(), aOutParamIndex, aOutParam);
    }

    // The macros should have inserted some text into the document
    css::uno::Reference<css::text::XTextDocument> xTextDocument(mxComponent,
                                                                css::uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"text from macro1𐑑𐑧𐑒𐑕𐑑 𐑓𐑮𐑪𐑥 𐑥𐑨𐑒𐑮𐑴2"_ustr,
                         xTextDocument->getText()->getString());
}

void XmloffPythonTest::testLoadDocument()
{
    loadFromFile(u"python-macro-flat.fodt");

    checkDocumentMacros();
}

void XmloffPythonTest::testRoundtrip()
{
    loadFromFile(u"python-macro-flat.fodt");
    saveAndReload(TestFilter::FODT);

    checkDocumentMacros();
}

CPPUNIT_TEST_SUITE_REGISTRATION(XmloffPythonTest);
} // namespace

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
