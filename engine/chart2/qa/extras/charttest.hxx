/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <test/unoapixml_test.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/propertysequence.hxx>

#include <com/sun/star/sheet/XSpreadsheetDocument.hpp>
#include <com/sun/star/container/XIndexAccess.hpp>
#include <com/sun/star/container/XNamed.hpp>
#include <com/sun/star/table/XTableChartsSupplier.hpp>
#include <com/sun/star/table/XTableChart.hpp>
#include <com/sun/star/table/XTablePivotChartsSupplier.hpp>
#include <com/sun/star/table/XTablePivotChart.hpp>
#include <com/sun/star/document/XEmbeddedObjectSupplier.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/frame/XStorable.hpp>

#include <o3tl/string_view.hxx>
#include <span>
#include <rtl/math.hxx>
#include <svx/charthelper.hxx>

#include <com/sun/star/chart2/AxisType.hpp>
#include <com/sun/star/chart2/XAnyDescriptionAccess.hpp>
#include <com/sun/star/chart2/XChartDocument.hpp>
#include <com/sun/star/chart2/XChartTypeContainer.hpp>
#include <com/sun/star/chart2/XCoordinateSystemContainer.hpp>
#include <com/sun/star/chart2/XDataSeriesContainer.hpp>
#include <com/sun/star/chart2/XFormattedString.hpp>
#include <com/sun/star/chart2/XTitle.hpp>
#include <com/sun/star/chart2/XTitled.hpp>
#include <com/sun/star/chart2/data/XLabeledDataSequence.hpp>
#include <com/sun/star/chart2/data/XDataSource.hpp>
#include <com/sun/star/chart/XChartDataArray.hpp>
#include <com/sun/star/chart2/XInternalDataProvider.hpp>
#include <com/sun/star/chart/XDateCategories.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/drawing/XDrawPageSupplier.hpp>
#include <com/sun/star/chart/XChartDocument.hpp>
#include <com/sun/star/text/XTextEmbeddedObjectsSupplier.hpp>
#include <com/sun/star/util/XNumberFormatsSupplier.hpp>
#include <com/sun/star/util/XUpdatable.hpp>
#include <com/sun/star/chart2/XColorScheme.hpp>
#include <com/sun/star/util/NumberFormat.hpp>
#include <com/sun/star/util/NumberFormatter.hpp>

#include <unonames.hxx>

#include <com/sun/star/embed/Aspects.hpp>
#include <com/sun/star/embed/XVisualObject.hpp>
#include <com/sun/star/chart2/RelativeSize.hpp>

class ChartTest : public UnoApiXmlTest
{
public:
    ChartTest(const OUString& path)
        : UnoApiXmlTest(path)
    {
    }


    cpo::uno::Reference<css::lang::XComponent> getChartCompFromSheet(sal_Int32 nSheet, sal_Int32 nChart);
    cpo::uno::Reference<css::chart2::XChartDocument> getChartDocFromSheet(sal_Int32 nSheet);
    cpo::uno::Reference<css::table::XTablePivotCharts> getTablePivotChartsFromSheet(sal_Int32 nSheet);
    cpo::uno::Reference<css::chart2::XChartDocument> getPivotChartDocFromSheet(sal_Int32 nSheet);
    cpo::uno::Reference<css::chart2::XChartDocument>
    getPivotChartDocFromSheet(cpo::uno::Reference<css::table::XTablePivotCharts> const& xTablePivotCharts,
                              sal_Int32 nIndex);
    cpo::uno::Reference<css::chart2::XChartType>
    getChartTypeFromDoc(cpo::uno::Reference<css::chart2::XChartDocument> const& xChartDoc, sal_Int32 nChartType,
                        sal_Int32 nCooSys = 0);
    cpo::uno::Reference<css::chart2::XAxis> getAxisFromDoc(const cpo::uno::Reference<css::chart2::XChartDocument>& xChartDoc,
                                            sal_Int32 nCooSys, sal_Int32 nAxisDim,
                                            sal_Int32 nAxisIndex);
    sal_Int32 getNumberOfDataSeries(cpo::uno::Reference<css::chart2::XChartDocument> const& xChartDoc,
                                    sal_Int32 nChartType = 0, sal_Int32 nCooSys = 0);
    cpo::uno::Reference<css::chart2::XDataSeries>
    getDataSeriesFromDoc(cpo::uno::Reference<css::chart2::XChartDocument> const& xChartDoc,
                         sal_Int32 nDataSeries, sal_Int32 nChartType = 0, sal_Int32 nCooSys = 0);
    cpo::uno::Reference<css::chart2::data::XDataSequence>
    getLabelDataSequenceFromDoc(cpo::uno::Reference<css::chart2::XChartDocument> const& xChartDoc,
                                sal_Int32 nDataSeries = 0, sal_Int32 nChartType = 0);
    cpo::uno::Reference<css::chart2::data::XDataSequence>
    getDataSequenceFromDocByRole(cpo::uno::Reference<css::chart2::XChartDocument> const& xChartDoc,
                                 std::u16string_view rRole, sal_Int32 nDataSeries = 0,
                                 sal_Int32 nChartType = 0);
    cpo::uno::Sequence<OUString> getWriterChartColumnDescriptions();
    std::vector<std::vector<double>>
    getDataSeriesYValuesFromChartType(const cpo::uno::Reference<css::chart2::XChartType>& xCT);
    std::vector<cpo::uno::Sequence<cpo::uno::Any>>
    getDataSeriesLabelsFromChartType(const cpo::uno::Reference<css::chart2::XChartType>& xCT);
    cpo::uno::Reference<css::chart::XChartDocument> getChartDocFromDrawImpress(sal_Int32 nPage,
                                                                     sal_Int32 nShape);
    cpo::uno::Reference<css::chart::XChartDocument> getChartDocFromWriter(sal_Int32 nShape);
    OUString getTitleString(const cpo::uno::Reference<css::chart2::XTitled>& xTitled);
    sal_Int32 getNumberFormatFromAxis(const cpo::uno::Reference<css::chart2::XAxis>& xAxis);
    sal_Int16 getNumberFormatType(const cpo::uno::Reference<css::chart2::XChartDocument>& xChartDoc,
                                  sal_Int32 nNumberFormat);
    cpo::uno::Reference<css::drawing::XShape>
    getShapeByName(const cpo::uno::Reference<css::drawing::XShapes>& rShapes, const OUString& rName,
                   const std::function<bool(const cpo::uno::Reference<css::drawing::XShape>&)>& pCondition
                   = nullptr);

    // Draw chart and return shapes
    cpo::uno::Reference<css::drawing::XShapes>
    getUpdatedChartShapes(const cpo::uno::Reference<css::chart2::XChartDocument>& xChartDoc);

    // Check that positive/negative values are colored with first/second scheme
    // color (only applies to waterfall)
    void testPosNegColors(const cpo::uno::Reference<css::chart2::XChartDocument>& xChartDoc,
                                  std::span<const double> aValues);

    // Check that category shift is applied (points don't start on vertical axis)
    void testCatShift(const cpo::uno::Reference<css::chart2::XChartDocument>& xChartDoc,
                               sal_Int32 nBars);
};

cpo::uno::Reference< css::lang::XComponent > ChartTest::getChartCompFromSheet( sal_Int32 nSheet, sal_Int32 nChart )
{
    // let us assume that we only have one chart per sheet

    cpo::uno::Reference< css::sheet::XSpreadsheetDocument > xDoc(mxComponent, cpo::uno::UNO_QUERY_THROW);

    cpo::uno::Reference< css::container::XIndexAccess > xIA(xDoc->getSheets(), cpo::uno::UNO_QUERY_THROW);

    cpo::uno::Reference< css::table::XTableChartsSupplier > xChartSupplier( xIA->getByIndex(nSheet), cpo::uno::UNO_QUERY_THROW);

    cpo::uno::Reference< css::table::XTableCharts > xCharts = xChartSupplier->getCharts();
    CPPUNIT_ASSERT(xCharts.is());

    cpo::uno::Reference< css::container::XIndexAccess > xIACharts(xCharts, cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference< css::table::XTableChart > xChart( xIACharts->getByIndex(nChart), cpo::uno::UNO_QUERY_THROW);

    cpo::uno::Reference< css::document::XEmbeddedObjectSupplier > xEmbObjectSupplier(xChart, cpo::uno::UNO_QUERY_THROW);

    cpo::uno::Reference< css::lang::XComponent > xChartComp( xEmbObjectSupplier->getEmbeddedObject(), cpo::uno::UNO_SET_THROW );

    return xChartComp;

}

cpo::uno::Reference< css::chart2::XChartDocument > ChartTest::getChartDocFromSheet( sal_Int32 nSheet )
{
    cpo::uno::Reference< css::chart2::XChartDocument > xChartDoc ( getChartCompFromSheet(nSheet, 0), cpo::uno::UNO_QUERY_THROW );

    // Update the chart view, so that its draw page is updated and ready for the test
    cpo::uno::Reference<css::frame::XModel> xModel(xChartDoc, cpo::uno::UNO_QUERY_THROW);
    ChartHelper::updateChart(xModel);

    return xChartDoc;
}

cpo::uno::Reference<css::table::XTablePivotCharts> ChartTest::getTablePivotChartsFromSheet(sal_Int32 nSheet)
{
    cpo::uno::Reference<css::sheet::XSpreadsheetDocument> xDoc(mxComponent, cpo::uno::UNO_QUERY_THROW);

    cpo::uno::Reference<css::container::XIndexAccess> xIA(xDoc->getSheets(), cpo::uno::UNO_QUERY_THROW);

    cpo::uno::Reference<css::table::XTablePivotChartsSupplier> xChartSupplier(xIA->getByIndex(nSheet), cpo::uno::UNO_QUERY_THROW);

    cpo::uno::Reference<css::table::XTablePivotCharts> xTablePivotCharts = xChartSupplier->getPivotCharts();
    CPPUNIT_ASSERT(xTablePivotCharts.is());

    return xTablePivotCharts;
}

cpo::uno::Reference<css::chart2::XChartDocument> ChartTest::getPivotChartDocFromSheet(sal_Int32 nSheet)
{
    cpo::uno::Reference<css::table::XTablePivotCharts> xTablePivotCharts = getTablePivotChartsFromSheet(nSheet);

    cpo::uno::Reference<css::container::XIndexAccess> xIACharts(xTablePivotCharts, cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::table::XTablePivotChart> xTablePivotChart(xIACharts->getByIndex(0), cpo::uno::UNO_QUERY_THROW);

    cpo::uno::Reference<css::document::XEmbeddedObjectSupplier> xEmbObjectSupplier(xTablePivotChart, cpo::uno::UNO_QUERY_THROW);

    cpo::uno::Reference<css::lang::XComponent> xChartComp(xEmbObjectSupplier->getEmbeddedObject(), cpo::uno::UNO_SET_THROW);
    cpo::uno::Reference<css::chart2::XChartDocument> xChartDoc(xChartComp, cpo::uno::UNO_QUERY_THROW);
    return xChartDoc;
}

cpo::uno::Reference<css::chart2::XChartDocument> ChartTest::getPivotChartDocFromSheet(cpo::uno::Reference<css::table::XTablePivotCharts> const & xTablePivotCharts, sal_Int32 nIndex)
{
    cpo::uno::Reference<css::container::XIndexAccess> xIACharts(xTablePivotCharts, cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::table::XTablePivotChart> xTablePivotChart(xIACharts->getByIndex(nIndex), cpo::uno::UNO_QUERY_THROW);

    cpo::uno::Reference<css::document::XEmbeddedObjectSupplier> xEmbObjectSupplier(xTablePivotChart, cpo::uno::UNO_QUERY_THROW);

    cpo::uno::Reference<css::lang::XComponent> xChartComp(xEmbObjectSupplier->getEmbeddedObject(), cpo::uno::UNO_SET_THROW);

    cpo::uno::Reference<css::chart2::XChartDocument> xChartDoc(xChartComp, cpo::uno::UNO_QUERY_THROW);
    return xChartDoc;
}

cpo::uno::Reference< css::chart2::XChartType > ChartTest::getChartTypeFromDoc( cpo::uno::Reference< css::chart2::XChartDocument > const & xChartDoc,
                                                                sal_Int32 nChartType, sal_Int32 nCooSys )
{
    CPPUNIT_ASSERT( xChartDoc.is() );

    cpo::uno::Reference<css::chart2::XDiagram > xDiagram = xChartDoc->getFirstDiagram();
    CPPUNIT_ASSERT( xDiagram.is() );

    cpo::uno::Reference< css::chart2::XCoordinateSystemContainer > xCooSysContainer( xDiagram, cpo::uno::UNO_QUERY_THROW );

    cpo::uno::Sequence< cpo::uno::Reference< css::chart2::XCoordinateSystem > > xCooSysSequence( xCooSysContainer->getCoordinateSystems());
    CPPUNIT_ASSERT( xCooSysSequence.getLength() > nCooSys );

    cpo::uno::Reference< css::chart2::XChartTypeContainer > xChartTypeContainer( xCooSysSequence[nCooSys], cpo::uno::UNO_QUERY_THROW );

    cpo::uno::Sequence< cpo::uno::Reference< css::chart2::XChartType > > xChartTypeSequence( xChartTypeContainer->getChartTypes() );
    CPPUNIT_ASSERT( xChartTypeSequence.getLength() > nChartType );

    return xChartTypeSequence[nChartType];
}

cpo::uno::Reference<css::chart2::XAxis> ChartTest::getAxisFromDoc(
    const cpo::uno::Reference<css::chart2::XChartDocument>& xChartDoc, sal_Int32 nCooSys, sal_Int32 nAxisDim, sal_Int32 nAxisIndex )
{
    cpo::uno::Reference<css::chart2::XDiagram> xDiagram = xChartDoc->getFirstDiagram();
    CPPUNIT_ASSERT(xDiagram.is());

    cpo::uno::Reference<css::chart2::XCoordinateSystemContainer> xCooSysContainer(xDiagram, cpo::uno::UNO_QUERY_THROW);

    cpo::uno::Sequence<cpo::uno::Reference<css::chart2::XCoordinateSystem> > xCooSysSequence = xCooSysContainer->getCoordinateSystems();
    CPPUNIT_ASSERT(xCooSysSequence.getLength() > nCooSys);

    cpo::uno::Reference<css::chart2::XCoordinateSystem> xCoord = xCooSysSequence[nCooSys];
    CPPUNIT_ASSERT(xCoord.is());

    cpo::uno::Reference<css::chart2::XAxis> xAxis = xCoord->getAxisByDimension(nAxisDim, nAxisIndex);
    CPPUNIT_ASSERT(xAxis.is());

    return xAxis;
}

sal_Int32 ChartTest::getNumberOfDataSeries(cpo::uno::Reference<css::chart2::XChartDocument> const & xChartDoc,
                                sal_Int32 nChartType, sal_Int32 nCooSys)
{
    cpo::uno::Reference<css::chart2::XChartType> xChartType = getChartTypeFromDoc(xChartDoc, nChartType, nCooSys);
    cpo::uno::Reference<css::chart2::XDataSeriesContainer> xDataSeriesContainer(xChartType, cpo::uno::UNO_QUERY_THROW);

    cpo::uno::Sequence<cpo::uno::Reference<css::chart2::XDataSeries>> xSeriesSequence(xDataSeriesContainer->getDataSeries());
    return xSeriesSequence.getLength();
}

cpo::uno::Reference< css::chart2::XDataSeries > ChartTest::getDataSeriesFromDoc(cpo::uno::Reference<css::chart2::XChartDocument> const & xChartDoc,
                                                      sal_Int32 nDataSeries, sal_Int32 nChartType,
                                                      sal_Int32 nCooSys)
{
    cpo::uno::Reference< css::chart2::XChartType > xChartType = getChartTypeFromDoc( xChartDoc, nChartType, nCooSys );
    cpo::uno::Reference< css::chart2::XDataSeriesContainer > xDataSeriesContainer( xChartType, cpo::uno::UNO_QUERY_THROW );

    cpo::uno::Sequence< cpo::uno::Reference< css::chart2::XDataSeries > > xSeriesSequence( xDataSeriesContainer->getDataSeries() );
    CPPUNIT_ASSERT( xSeriesSequence.getLength() > nDataSeries );

    cpo::uno::Reference< css::chart2::XDataSeries > xSeries = xSeriesSequence[nDataSeries];

    return xSeries;
}

cpo::uno::Reference< css::chart2::data::XDataSequence > ChartTest::getLabelDataSequenceFromDoc(
        cpo::uno::Reference< css::chart2::XChartDocument > const & xChartDoc,
        sal_Int32 nDataSeries, sal_Int32 nChartType )
{
    cpo::uno::Reference< css::chart2::XDataSeries > xDataSeries =
        getDataSeriesFromDoc( xChartDoc, nDataSeries, nChartType );
    CPPUNIT_ASSERT(xDataSeries.is());
    cpo::uno::Reference< css::chart2::data::XDataSource > xDataSource( xDataSeries, cpo::uno::UNO_QUERY_THROW );
    const cpo::uno::Sequence< cpo::uno::Reference< css::chart2::data::XLabeledDataSequence > > xDataSequences =
        xDataSource->getDataSequences();
    for(auto const & lds : xDataSequences)
    {
        cpo::uno::Reference< css::chart2::data::XDataSequence> xLabelSeq = lds->getLabel();
        if(!xLabelSeq.is())
            continue;

        return xLabelSeq;
    }

    CPPUNIT_FAIL("no Label sequence found");
}

cpo::uno::Reference< css::chart2::data::XDataSequence > ChartTest::getDataSequenceFromDocByRole(
        cpo::uno::Reference< css::chart2::XChartDocument > const & xChartDoc, std::u16string_view rRole,
        sal_Int32 nDataSeries, sal_Int32 nChartType )
{
    cpo::uno::Reference< css::chart2::XDataSeries > xDataSeries =
        getDataSeriesFromDoc( xChartDoc, nDataSeries, nChartType );
    CPPUNIT_ASSERT(xDataSeries.is());
    cpo::uno::Reference< css::chart2::data::XDataSource > xDataSource( xDataSeries, cpo::uno::UNO_QUERY_THROW );
    const cpo::uno::Sequence< cpo::uno::Reference< css::chart2::data::XLabeledDataSequence > > xDataSequences =
        xDataSource->getDataSequences();
    for(auto const & lds : xDataSequences)
    {
        cpo::uno::Reference< css::chart2::data::XDataSequence> xLabelSeq = lds->getValues();
        if(!xLabelSeq.is())
            continue;

        OUString aRoleName = xLabelSeq->getPropertyValue(u"Role"_ustr).get<OUString>();

        if(aRoleName == rRole)
            return xLabelSeq;
    }

    return cpo::uno::Reference< css::chart2::data::XDataSequence > ();
}

cpo::uno::Sequence < OUString > ChartTest::getWriterChartColumnDescriptions()
{
    cpo::uno::Reference<css::drawing::XDrawPageSupplier> xDrawPageSupplier(mxComponent, cpo::uno::UNO_QUERY);
    cpo::uno::Reference<css::drawing::XDrawPage> xDrawPage = xDrawPageSupplier->getDrawPage();
    cpo::uno::Reference<css::drawing::XShape> xShape(xDrawPage->getByIndex(0), cpo::uno::UNO_QUERY);
    CPPUNIT_ASSERT( xShape.is() );
    cpo::uno::Reference< css::chart2::XChartDocument > xChartDoc;
    xChartDoc.set( xShape->getPropertyValue( u"Model"_ustr ), cpo::uno::UNO_QUERY );
    CPPUNIT_ASSERT( xChartDoc.is() );
    CPPUNIT_ASSERT( xChartDoc->getDataProvider().is() );
    cpo::uno::Reference< css::chart2::XAnyDescriptionAccess > xAnyDescriptionAccess ( xChartDoc->getDataProvider(), cpo::uno::UNO_QUERY_THROW );
    cpo::uno::Sequence< OUString > seriesList = xAnyDescriptionAccess->getColumnDescriptions();
    return seriesList;
}

std::vector<std::vector<double> > ChartTest::getDataSeriesYValuesFromChartType( const cpo::uno::Reference<css::chart2::XChartType>& xCT )
{
    CPPUNIT_ASSERT(xCT.is());
    const cpo::uno::Sequence<cpo::uno::Reference<css::chart2::XDataSeries> > aDataSeriesSeq = xCT->getDataSeries();

    std::vector<std::vector<double> > aRet;
    for (cpo::uno::Reference<css::chart2::XDataSeries> const & ds : aDataSeriesSeq)
    {
        CPPUNIT_ASSERT(ds.is());
        const cpo::uno::Sequence<cpo::uno::Reference<css::chart2::data::XLabeledDataSequence> > aDataSeqs = ds->getDataSequences();
        for (auto const & lds : aDataSeqs)
        {
            cpo::uno::Reference<css::chart2::data::XDataSequence> xValues = lds->getValues();
            CPPUNIT_ASSERT(xValues.is());
            if (!xValues.is())
                continue;

            OUString aRoleName;
            xValues->getPropertyValue(u"Role"_ustr) >>= aRoleName;
            if (aRoleName == "values-y")
            {
                const cpo::uno::Sequence<cpo::uno::Any> aData = xValues->getData();
                std::vector<double> aValues;
                aValues.reserve(aData.getLength());
                for (cpo::uno::Any const & any : aData)
                {
                    double fVal;
                    if (any >>= fVal)
                        aValues.push_back(fVal);
                    else
                        aValues.push_back(std::numeric_limits<double>::quiet_NaN());
                }
                aRet.push_back(aValues);
            }
        }
    }

    return aRet;
}

std::vector<cpo::uno::Sequence<cpo::uno::Any> > ChartTest::getDataSeriesLabelsFromChartType( const cpo::uno::Reference<css::chart2::XChartType>& xCT )
{
    OUString aLabelRole = xCT->getRoleOfSequenceForSeriesLabel();

    const cpo::uno::Sequence<cpo::uno::Reference<css::chart2::XDataSeries> > aDataSeriesSeq = xCT->getDataSeries();

    std::vector<cpo::uno::Sequence<cpo::uno::Any> > aRet;
    for (auto const & ds : aDataSeriesSeq)
    {
        cpo::uno::Reference<css::chart2::data::XDataSource> xDSrc(ds, cpo::uno::UNO_QUERY);
        CPPUNIT_ASSERT(xDSrc.is());
        const cpo::uno::Sequence<cpo::uno::Reference<css::chart2::data::XLabeledDataSequence> > aDataSeqs = xDSrc->getDataSequences();
        for (auto const & lds : aDataSeqs)
        {
            cpo::uno::Reference<css::chart2::data::XDataSequence> xValues = lds->getValues();
            CPPUNIT_ASSERT(xValues.is());
            if (!xValues.is())
                continue;

            OUString aRoleName;
            xValues->getPropertyValue(u"Role"_ustr) >>= aRoleName;
            if (aRoleName == aLabelRole)
            {
                cpo::uno::Reference<css::chart2::data::XLabeledDataSequence> xLabel = lds;
                CPPUNIT_ASSERT(xLabel.is());
                cpo::uno::Reference<css::chart2::data::XDataSequence> xDS2 = xLabel->getLabel();
                CPPUNIT_ASSERT(xDS2.is());
                cpo::uno::Sequence<cpo::uno::Any> aData = xDS2->getData();
                aRet.push_back(aData);
            }
        }
    }

    return aRet;
}

cpo::uno::Reference<css::chart::XChartDocument> ChartTest::getChartDocFromDrawImpress(
    sal_Int32 nPage, sal_Int32 nShape )
{
    cpo::uno::Reference<css::chart::XChartDocument> xEmpty;

    cpo::uno::Reference<css::drawing::XDrawPagesSupplier> xPages(mxComponent, cpo::uno::UNO_QUERY);
    if (!xPages.is())
        return xEmpty;

    cpo::uno::Reference<css::drawing::XDrawPage> xPage(
        xPages->getDrawPages()->getDrawPageByIndex(nPage), cpo::uno::UNO_SET_THROW);

    cpo::uno::Reference<css::beans::XPropertySet> xShapeProps(xPage->getByIndex(nShape), cpo::uno::UNO_QUERY);
    if (!xShapeProps.is())
        return xEmpty;

    cpo::uno::Reference<css::frame::XModel> xDocModel;
    xShapeProps->getPropertyValue(u"Model"_ustr) >>= xDocModel;
    if (!xDocModel.is())
        return xEmpty;

    cpo::uno::Reference<css::chart::XChartDocument> xChartDoc(xDocModel, cpo::uno::UNO_QUERY);
    return xChartDoc;
}


cpo::uno::Reference<css::chart::XChartDocument> ChartTest::getChartDocFromWriter( sal_Int32 nShape )
{
    // DO NOT use XDrawPageSupplier since SwVirtFlyDrawObj are not created
    // during import, only in layout!
    cpo::uno::Reference<css::text::XTextEmbeddedObjectsSupplier> xEOS(mxComponent, cpo::uno::UNO_QUERY);
    CPPUNIT_ASSERT(xEOS.is());
    cpo::uno::Reference<css::container::XIndexAccess> xEmbeddeds(xEOS->getEmbeddedObjects(), cpo::uno::UNO_QUERY);
    CPPUNIT_ASSERT(xEmbeddeds.is());

    cpo::uno::Reference<css::beans::XPropertySet> xShapeProps(xEmbeddeds->getByIndex(nShape), cpo::uno::UNO_QUERY);
    CPPUNIT_ASSERT(xShapeProps.is());

    cpo::uno::Reference<css::frame::XModel> xDocModel;
    xShapeProps->getPropertyValue(u"Model"_ustr) >>= xDocModel;
    CPPUNIT_ASSERT(xDocModel.is());

    cpo::uno::Reference<css::chart::XChartDocument> xChartDoc(xDocModel, cpo::uno::UNO_QUERY);
    return xChartDoc;
}

OUString ChartTest::getTitleString( const cpo::uno::Reference<css::chart2::XTitled>& xTitled )
{
    cpo::uno::Reference<css::chart2::XTitle> xTitle = xTitled->getTitleObject();
    CPPUNIT_ASSERT(xTitle.is());
    const cpo::uno::Sequence<cpo::uno::Reference<css::chart2::XFormattedString> > aFSSeq = xTitle->getText();
    OUStringBuffer aText;
    for (auto const & fs : aFSSeq)
        aText.append(fs->getString());

    return aText.makeStringAndClear();
}

sal_Int32 ChartTest::getNumberFormatFromAxis( const cpo::uno::Reference<css::chart2::XAxis>& xAxis )
{
    CPPUNIT_ASSERT(xAxis.is());
    sal_Int32 nNumberFormat = -1;
    bool bSuccess = xAxis->getPropertyValue(CHART_UNONAME_NUMFMT) >>= nNumberFormat;
    CPPUNIT_ASSERT(bSuccess);

    return nNumberFormat;
}

sal_Int16 ChartTest::getNumberFormatType( const cpo::uno::Reference<css::chart2::XChartDocument>& xChartDoc, sal_Int32 nNumberFormat )
{
    cpo::uno::Reference<css::util::XNumberFormatsSupplier> xNFS(xChartDoc, cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::util::XNumberFormats> xNumberFormats = xNFS->getNumberFormats();
    CPPUNIT_ASSERT(xNumberFormats.is());

    cpo::uno::Reference<css::beans::XPropertySet> xNumPS = xNumberFormats->getByKey(nNumberFormat);
    CPPUNIT_ASSERT(xNumPS.is());

    sal_Int16 nType = css::util::NumberFormat::UNDEFINED;
    xNumPS->getPropertyValue(u"Type"_ustr) >>= nType;

    return nType;
}

cpo::uno::Reference<css::drawing::XShape>
ChartTest::getShapeByName(const cpo::uno::Reference<css::drawing::XShapes>& rShapes, const OUString& rName,
               const std::function<bool(const cpo::uno::Reference<css::drawing::XShape>&)>& pCondition)
{
    for (sal_Int32 i = 0; i < rShapes->getCount(); ++i)
    {
        cpo::uno::Reference<css::drawing::XShapes> xShapes(rShapes->getByIndex(i), cpo::uno::UNO_QUERY);
        if (xShapes.is())
        {
            cpo::uno::Reference<css::drawing::XShape> xRet = getShapeByName(xShapes, rName, pCondition);
            if (xRet.is())
                return xRet;
        }
        cpo::uno::Reference<css::container::XNamed> xNamedShape(rShapes->getByIndex(i), cpo::uno::UNO_QUERY);
        if (xNamedShape->getName() == rName)
        {
            cpo::uno::Reference<css::drawing::XShape> xShape(xNamedShape, cpo::uno::UNO_QUERY);
            if (pCondition == nullptr || pCondition(xShape))
                return xShape;
        }
    }
    return cpo::uno::Reference<css::drawing::XShape>();
}

cpo::uno::Reference<css::drawing::XShapes>
ChartTest::getUpdatedChartShapes(const cpo::uno::Reference<css::chart2::XChartDocument>& xChartDoc)
{
    cpo::uno::Reference<css::util::XUpdatable>(xChartDoc, cpo::uno::UNO_QUERY_THROW)->update();
    cpo::uno::Reference<css::drawing::XDrawPageSupplier> xDrawPageSupplier(
        xChartDoc, cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::drawing::XDrawPage> xDrawPage(xDrawPageSupplier->getDrawPage(),
                                                          cpo::uno::UNO_SET_THROW);
    return cpo::uno::Reference<css::drawing::XShapes>(xDrawPage->getByIndex(0),
                                                      cpo::uno::UNO_QUERY_THROW);
}

void ChartTest::testPosNegColors(
    const cpo::uno::Reference<css::chart2::XChartDocument>& xChartDoc,
    std::span<const double> aValues)
{
    cpo::uno::Reference<css::chart2::XColorScheme> xColorScheme(
        xChartDoc->getFirstDiagram()->getDefaultColorScheme(), cpo::uno::UNO_SET_THROW);
    const sal_Int32 nPositiveColor = xColorScheme->getColorByIndex(0);
    const sal_Int32 nNegativeColor = xColorScheme->getColorByIndex(1);
    CPPUNIT_ASSERT(nPositiveColor != nNegativeColor);

    cpo::uno::Reference<css::container::XIndexAccess> xBars(
        getShapeByName(getUpdatedChartShapes(xChartDoc), u"CID/D=0:CS=0:CT=0:Series=0"_ustr),
        cpo::uno::UNO_QUERY_THROW);
    const sal_Int32 nValues = aValues.size();
    CPPUNIT_ASSERT_EQUAL(nValues, xBars->getCount());

    for (sal_Int32 i = 0; i < nValues; ++i)
    {
        cpo::uno::Reference<css::beans::XPropertySet> xBar(xBars->getByIndex(i),
                                                           cpo::uno::UNO_QUERY_THROW);
        sal_Int32 nFillColor = 0;
        CPPUNIT_ASSERT(xBar->getPropertyValue(u"FillColor"_ustr) >>= nFillColor);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(OString("bar " + OString::number(i)).getStr(),
                                     aValues[i] >= 0 ? nPositiveColor : nNegativeColor,
                                     nFillColor);
    }
}

void ChartTest::testCatShift(
    const cpo::uno::Reference<css::chart2::XChartDocument>& xChartDoc, sal_Int32 nBars)
{
    cpo::uno::Reference<css::chart2::XAxis> xAxis = getAxisFromDoc(xChartDoc, 0, 0, 0);
    CPPUNIT_ASSERT(xAxis.is());
    css::chart2::ScaleData aScaleData = xAxis->getScaleData();
    CPPUNIT_ASSERT(aScaleData.ShiftedCategoryPosition);

    cpo::uno::Reference<css::drawing::XShapes> xShapes = getUpdatedChartShapes(xChartDoc);
    cpo::uno::Reference<css::container::XIndexAccess> xBars(
        getShapeByName(xShapes, u"CID/D=0:CS=0:CT=0:Series=0"_ustr), cpo::uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(nBars, xBars->getCount());
    cpo::uno::Reference<css::drawing::XShape> xPlotArea(
        getShapeByName(xShapes, u"PlotAreaExcludingAxes"_ustr), cpo::uno::UNO_SET_THROW);

    cpo::uno::Reference<css::drawing::XShape> xFirstBar(xBars->getByIndex(0),
                                                        cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::drawing::XShape> xMiddleBar(xBars->getByIndex(nBars / 2),
                                                         cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::drawing::XShape> xLastBar(xBars->getByIndex(nBars - 1),
                                                       cpo::uno::UNO_QUERY_THROW);

    const sal_Int32 nMiddleWidth = xMiddleBar->getSize().Width;
    CPPUNIT_ASSERT(nMiddleWidth > 0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(nMiddleWidth, xFirstBar->getSize().Width, 2);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(nMiddleWidth, xLastBar->getSize().Width, 2);

    const css::awt::Point aPlotPos = xPlotArea->getPosition();
    const css::awt::Size aPlotSize = xPlotArea->getSize();
    CPPUNIT_ASSERT_GREATER(aPlotPos.X, xFirstBar->getPosition().X);
    CPPUNIT_ASSERT_LESS(aPlotPos.X + aPlotSize.Width,
                        xLastBar->getPosition().X + xLastBar->getSize().Width);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
