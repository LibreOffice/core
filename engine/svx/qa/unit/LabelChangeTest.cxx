/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include <sstream>
#include <string>

#include <boost/property_tree/json_parser.hpp>
#include <cppunit/TestAssert.h>
#include <cppunit/TestFixture.h>
#include <cppunit/extensions/HelperMacros.h>
#include <cppunit/plugin/TestPlugIn.h>
#include <svx/seclabel/SecurityLabelTarget.hxx>

class LabelChangeTest : public CppUnit::TestFixture
{
    void testCategoriesOnlyChange();
    void testRemoved();
    void testRequest();

    CPPUNIT_TEST_SUITE(LabelChangeTest);
    CPPUNIT_TEST(testCategoriesOnlyChange);
    CPPUNIT_TEST(testRemoved);
    CPPUNIT_TEST(testRequest);
    CPPUNIT_TEST_SUITE_END();
};

namespace
{
svx::seclabel::LabelSummary makeSummary(const OUString& rClassification,
                                        std::vector<OUString> aCountries)
{
    svx::seclabel::StanagCategory aCategory;
    aCategory.aTagName = u"Releasable To"_ustr;
    aCategory.aType = u"PERMISSIVE"_ustr;
    aCategory.aValues = std::move(aCountries);
    svx::seclabel::LabelSummary aSummary;
    aSummary.aClassification = rClassification;
    aSummary.aCategories.push_back(aCategory);
    aSummary.aMarking = rClassification + " RELEASABLE";
    return aSummary;
}

boost::property_tree::ptree readMessage(const OString& rMessage)
{
    std::stringstream aStream{ std::string(rMessage) };
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    return aTree;
}

boost::property_tree::ptree readState(const svx::seclabel::LabelChange& rChange)
{
    return readMessage(svx::seclabel::makeLabelChangeMessage(rChange)).get_child("state");
}

// The categories of the label rLabel of a message, as "Tag: value value" lines.
std::string categoriesOf(const boost::property_tree::ptree& rState, const std::string& rLabel)
{
    std::string aText;
    const auto oCategories = rState.get_child_optional(rLabel + ".categories");
    if (!oCategories)
        return aText;

    for (const auto& rCategory : *oCategories)
    {
        aText += rCategory.second.get<std::string>("tagName") + ":";
        for (const auto& rValue : rCategory.second.get_child("values"))
            aText += " " + rValue.second.get_value<std::string>();
        aText += "\n";
    }
    return aText;
}
}

void LabelChangeTest::testCategoriesOnlyChange()
{
    // Only the categories change, which the classifications alone cannot show.
    svx::seclabel::LabelSummary aAfter = makeSummary(u"SECRET"_ustr, { u"GBR"_ustr, u"USA"_ustr });
    svx::seclabel::StanagCategory aHandling;
    aHandling.aTagName = u"Handling"_ustr;
    aHandling.aType = u"RESTRICTIVE"_ustr;
    aHandling.aValues = { u"EXAMPLE"_ustr };
    aAfter.aCategories.push_back(aHandling);
    const svx::seclabel::LabelChange aChange
        = svx::seclabel::makeLabelChange(makeSummary(u"SECRET"_ustr, { u"USA"_ustr }), aAfter);
    CPPUNIT_ASSERT_EQUAL(u"changed"_ustr, aChange.aAction);

    const boost::property_tree::ptree aState = readState(aChange);
    CPPUNIT_ASSERT_EQUAL(std::string("SECRET"), aState.get<std::string>("label.classification"));
    CPPUNIT_ASSERT_EQUAL(std::string("SECRET"),
                         aState.get<std::string>("oldLabel.classification"));
    CPPUNIT_ASSERT_EQUAL(std::string("Releasable To: GBR USA\nHandling: EXAMPLE\n"),
                         categoriesOf(aState, "label"));
    CPPUNIT_ASSERT_EQUAL(std::string("Releasable To: USA\n"), categoriesOf(aState, "oldLabel"));
}

void LabelChangeTest::testRemoved()
{
    // A removed label gives an empty object, and the old label keeps its categories.
    const svx::seclabel::LabelChange aChange = svx::seclabel::makeLabelChange(
        makeSummary(u"SECRET"_ustr, { u"GBR"_ustr }), svx::seclabel::LabelSummary());
    CPPUNIT_ASSERT_EQUAL(u"removed"_ustr, aChange.aAction);

    const boost::property_tree::ptree aState = readState(aChange);
    CPPUNIT_ASSERT(aState.get_child("label").empty());
    CPPUNIT_ASSERT_EQUAL(std::string("SECRET"),
                         aState.get<std::string>("oldLabel.classification"));
    CPPUNIT_ASSERT_EQUAL(std::string("Releasable To: GBR\n"), categoriesOf(aState, "oldLabel"));
}

void LabelChangeTest::testRequest()
{
    // A request has the fields of a change under its own command name, with its id. A change
    // names the request only when the embedder was asked.
    svx::seclabel::LabelChange aChange = svx::seclabel::makeLabelChange(
        makeSummary(u"SECRET"_ustr, { u"GBR"_ustr }), makeSummary(u"SECRET"_ustr, { u"USA"_ustr }));
    CPPUNIT_ASSERT(!readState(aChange).get_child_optional("requestId"));

    aChange.nRequestId = 7;
    const boost::property_tree::ptree aRequest
        = readMessage(svx::seclabel::makeLabelRequestMessage(aChange));
    CPPUNIT_ASSERT_EQUAL(std::string(".uno:SecurityLabelRequest"),
                         aRequest.get<std::string>("commandName"));
    const boost::property_tree::ptree& rState = aRequest.get_child("state");
    CPPUNIT_ASSERT_EQUAL(7, rState.get<int>("requestId"));
    CPPUNIT_ASSERT_EQUAL(std::string("changed"), rState.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(std::string("SECRET RELEASABLE"), rState.get<std::string>("marking"));
    CPPUNIT_ASSERT_EQUAL(std::string("Releasable To: USA\n"), categoriesOf(rState, "label"));
    CPPUNIT_ASSERT_EQUAL(std::string("Releasable To: GBR\n"), categoriesOf(rState, "oldLabel"));
    CPPUNIT_ASSERT_EQUAL(7, readState(aChange).get<int>("requestId"));
}

CPPUNIT_TEST_SUITE_REGISTRATION(LabelChangeTest);

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
