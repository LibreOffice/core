/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Online contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <config.h>

#include <common/NumUtil.hpp>
#include <wsd/AdminModel.hpp>
#include <wsd/Storage.hpp>

#include <test/lokassert.hpp>

#include <cppunit/TestAssert.h>
#include <cppunit/extensions/HelperMacros.h>

#include <cstdint>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <string_view>

/// Tests the save_errors_* lines of getMetrics and their description in metrics.txt.
class SaveErrorsWhiteBoxTests : public CPPUNIT_NS::TestFixture
{
    CPPUNIT_TEST_SUITE(SaveErrorsWhiteBoxTests);
    CPPUNIT_TEST(testCounts);
    CPPUNIT_TEST(testDocumented);
    CPPUNIT_TEST_SUITE_END();

    void testCounts();
    void testDocumented();
};

namespace
{
/// Maps each save_errors_* line of model, labels included, to its value.
std::map<std::string, uint64_t> readSaveErrorMetrics(const AdminModel& model)
{
    std::ostringstream oss;
    model.getSaveErrorMetrics(oss);

    std::map<std::string, uint64_t> metrics;
    std::istringstream iss(oss.str());
    std::string line;
    while (std::getline(iss, line))
    {
        const std::size_t space = line.rfind(' ');
        if (space == std::string::npos)
            continue;

        const auto [value, parsed] = NumUtil::u64FromString(line.substr(space + 1));
        if (parsed)
            metrics[line.substr(0, space)] = value;
    }
    return metrics;
}
} // namespace

void SaveErrorsWhiteBoxTests::testCounts()
{
    constexpr std::string_view testname = __func__;
    using Result = StorageBase::UploadResult::Result;

    // The model of the test belongs to the thread that creates it.
    AdminModel model;

    // A failure that never happened still has its line, with 0.
    const std::map<std::string, uint64_t> before = readSaveErrorMetrics(model);
    LOK_ASSERT_EQUAL(uint64_t(0), before.at("save_errors_bgsave"));
    LOK_ASSERT_EQUAL(uint64_t(0), before.at("save_errors_upload{result=\"failed\"}"));

    model.addSaveError(AdminModel::BgSaveErrorName);
    model.addSaveError(AdminModel::saveErrorName(Result::TOO_LARGE));
    model.addSaveError(AdminModel::saveErrorName(Result::TOO_LARGE));
    model.addSaveError(AdminModel::saveErrorName(Result::DOC_CHANGED));
    model.addSaveError(AdminModel::uploadFailureName(502));
    model.addSaveError(AdminModel::uploadFailureName(502));
    model.addSaveError(AdminModel::uploadFailureName(0));
    model.addSaveError(AdminModel::saveErrorName(AdminModel::SaveError::TIMEOUT));
    model.addSaveError(AdminModel::saveErrorName(AdminModel::SaveError::GIVE_UP));
    model.addSaveError(AdminModel::saveErrorName(AdminModel::SaveError::GIVE_UP));
    model.addSaveError(AdminModel::saveErrorName(AdminModel::DataLoss::UPLOAD_FAILED));

    std::map<std::string, uint64_t> after = readSaveErrorMetrics(model);

    // One line per upload result other than OK.
    std::size_t uploadLines = 0;
    for (const auto& metric : after)
    {
        if (metric.first.starts_with("save_errors_upload{"))
            ++uploadLines;
    }
    LOK_ASSERT_EQUAL(StorageBase::UploadResult::ResultMax - 1, uploadLines);
    LOK_ASSERT_EQUAL(std::size_t(0), after.count("save_errors_upload{result=\"ok\"}"));

    // A status that never failed an upload has no line.
    LOK_ASSERT_EQUAL(std::size_t(0), after.count("save_errors_upload_failed{status=\"503\"}"));
    LOK_ASSERT_EQUAL(uint64_t(2), after["save_errors_upload_failed{status=\"502\"}"]);
    LOK_ASSERT_EQUAL(uint64_t(1), after["save_errors_upload_failed{status=\"none\"}"]);

    LOK_ASSERT_EQUAL(uint64_t(1), after["save_errors_timeout"]);
    LOK_ASSERT_EQUAL(uint64_t(2), after["save_errors_give_up"]);
    LOK_ASSERT_EQUAL(uint64_t(0), after.at("save_errors_core"));
    LOK_ASSERT_EQUAL(uint64_t(1), after["save_errors_data_loss{reason=\"upload_failed\"}"]);
    LOK_ASSERT_EQUAL(uint64_t(0), after.at("save_errors_data_loss{reason=\"unsaved_edits\"}"));
    LOK_ASSERT_EQUAL(uint64_t(0), after.at("save_errors_conflict_after_failed_upload"));

    LOK_ASSERT_EQUAL(uint64_t(1), after["save_errors_bgsave"]);
    LOK_ASSERT_EQUAL(uint64_t(2), after["save_errors_upload{result=\"too_large\"}"]);
    LOK_ASSERT_EQUAL(uint64_t(1), after["save_errors_upload{result=\"doc_changed\"}"]);
    LOK_ASSERT_EQUAL(uint64_t(0), after["save_errors_upload{result=\"failed\"}"]);
}

void SaveErrorsWhiteBoxTests::testDocumented()
{
    constexpr std::string_view testname = __func__;

    std::ifstream ifs(TDOC "/../../wsd/metrics.txt");
    LOK_ASSERT_MESSAGE("metrics.txt not found", ifs.good());
    std::stringstream doc;
    doc << ifs.rdbuf();
    const std::string text = doc.str();

    // A status has a line once an upload failed with it.
    AdminModel model;
    model.addSaveError(AdminModel::uploadFailureName(502));
    for (const auto& metric : readSaveErrorMetrics(model))
    {
        const std::string& line = metric.first;
        // save_errors_upload{result="too_large"} is documented as the metric name followed by
        // a line for result="too_large".
        const std::size_t brace = line.find('{');
        const std::string name = line.substr(0, brace);
        LOK_ASSERT_MESSAGE(name + " is not in metrics.txt",
                           text.find("    " + name) != std::string::npos);
        if (brace != std::string::npos)
        {
            const std::string label = line.substr(brace + 1, line.size() - brace - 2);
            // An HTTP status has no line of its own: the metric line documents it as
            // {status=<status>}.
            if (label.starts_with("status=\"") && label != "status=\"none\"")
                LOK_ASSERT_MESSAGE(name + "{status=<status>} is not in metrics.txt",
                                   text.find("    " + name + "{status=<status>} - ")
                                       != std::string::npos);
            else
                LOK_ASSERT_MESSAGE(label + " is not in metrics.txt",
                                   text.find(label + " - ") != std::string::npos);
        }
    }
}

CPPUNIT_TEST_SUITE_REGISTRATION(SaveErrorsWhiteBoxTests);

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
