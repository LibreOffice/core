/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <cmath>
#include <limits>
#include <test/bootstrapfixture.hxx>

#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/sheet/addin/XAnalysis.hpp>
#include <com/sun/star/uno/XInterface.hpp>

#include <com/sun/star/uno/Reference.hxx>

#include <comphelper/processfactory.hxx>

namespace
{
class Test : public test::BootstrapFixture
{
public:
    virtual void setUp() override;

protected:
    css::uno::Reference<css::sheet::addin::XAnalysis> mxAnalysis;
};

void Test::setUp()
{
    test::BootstrapFixture::setUp();
    auto xFactory(comphelper::getProcessServiceFactory());
    mxAnalysis.set(xFactory->createInstance(u"com.sun.star.sheet.addin.Analysis"_ustr),
                   css::uno::UNO_QUERY_THROW);
}

CPPUNIT_TEST_FIXTURE(Test, test_getDec2Hex)
{
    // Test that 'Places' argument accepts different numeric types
    CPPUNIT_ASSERT_EQUAL(u"000000006E"_ustr,
                         mxAnalysis->getDec2Hex({}, 110, css::uno::Any(sal_Int8(10))));
    CPPUNIT_ASSERT_EQUAL(u"000000006E"_ustr,
                         mxAnalysis->getDec2Hex({}, 110, css::uno::Any(sal_Int16(10))));
    CPPUNIT_ASSERT_EQUAL(u"000000006E"_ustr,
                         mxAnalysis->getDec2Hex({}, 110, css::uno::Any(sal_uInt16(10))));
    CPPUNIT_ASSERT_EQUAL(u"000000006E"_ustr,
                         mxAnalysis->getDec2Hex({}, 110, css::uno::Any(sal_Int32(10))));
    CPPUNIT_ASSERT_EQUAL(u"000000006E"_ustr,
                         mxAnalysis->getDec2Hex({}, 110, css::uno::Any(sal_uInt32(10))));
    CPPUNIT_ASSERT_EQUAL(u"000000006E"_ustr,
                         mxAnalysis->getDec2Hex({}, 110, css::uno::Any(sal_Int64(10))));
    CPPUNIT_ASSERT_EQUAL(u"000000006E"_ustr,
                         mxAnalysis->getDec2Hex({}, 110, css::uno::Any(sal_uInt64(10))));
    CPPUNIT_ASSERT_EQUAL(u"000000006E"_ustr,
                         mxAnalysis->getDec2Hex({}, 110, css::uno::Any(double(10))));
    CPPUNIT_ASSERT_EQUAL(u"000000006E"_ustr,
                         mxAnalysis->getDec2Hex({}, 110, css::uno::Any(float(10))));
}

CPPUNIT_TEST_FIXTURE(Test, test_imreal_imaginaryDecimalPrecision)
{
    // Integers
    CPPUNIT_ASSERT_EQUAL(0.0, mxAnalysis->getImreal(u"0"_ustr));
    CPPUNIT_ASSERT_EQUAL(1.0, mxAnalysis->getImreal(u"1"_ustr));
    CPPUNIT_ASSERT_EQUAL(-1.0, mxAnalysis->getImreal(u"-1"_ustr));

    // Decimal numbers
    CPPUNIT_ASSERT_EQUAL(0.5, mxAnalysis->getImreal(u"0.5"_ustr));
    CPPUNIT_ASSERT_EQUAL(0.375, mxAnalysis->getImreal(u"0.375"_ustr));
    CPPUNIT_ASSERT_EQUAL(-0.375, mxAnalysis->getImreal(u"-0.375"_ustr));
    CPPUNIT_ASSERT_EQUAL(0.375, mxAnalysis->getImreal(u"0,375"_ustr));

    // Exactly representable binary fractions
    CPPUNIT_ASSERT_EQUAL(0.125, mxAnalysis->getImreal(u"0.125"_ustr));
    CPPUNIT_ASSERT_EQUAL(0.625, mxAnalysis->getImaginary(u"0.625i"_ustr));

    // Scientific notation
    CPPUNIT_ASSERT_EQUAL(375.0, mxAnalysis->getImreal(u"375E0"_ustr));
    CPPUNIT_ASSERT_EQUAL(375.0, mxAnalysis->getImreal(u"3.75E2"_ustr));
    CPPUNIT_ASSERT_EQUAL(0.375, mxAnalysis->getImreal(u"375E-3"_ustr));
    CPPUNIT_ASSERT_EQUAL(-125.0, mxAnalysis->getImreal(u"-1.25e2"_ustr));

    // Precision
    CPPUNIT_ASSERT_EQUAL(0.1, mxAnalysis->getImreal(u"0.1"_ustr));
    CPPUNIT_ASSERT_EQUAL(0.9999999999999999, mxAnalysis->getImreal(u"0.9999999999999999"_ustr));
    CPPUNIT_ASSERT_EQUAL(1234567890123456789.0, mxAnalysis->getImreal(u"1234567890123456789"_ustr));

    CPPUNIT_ASSERT_EQUAL(1.2345678901234567, mxAnalysis->getImreal(u"1.2345678901234567"_ustr));

    CPPUNIT_ASSERT_EQUAL(123456789012345680.0, mxAnalysis->getImreal(u"123456789012345678"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, test_imreal_numericLimits)
{
    // Large finite values
    CPPUNIT_ASSERT_EQUAL(std::numeric_limits<double>::max(),
                         mxAnalysis->getImreal(u"1.7976931348623157E308"_ustr));

    CPPUNIT_ASSERT_EQUAL(1E307, mxAnalysis->getImreal(u"1E307"_ustr));
    CPPUNIT_ASSERT_EQUAL(1E308, mxAnalysis->getImreal(u"1E308"_ustr));

    // Smallest positive normal value
    CPPUNIT_ASSERT_EQUAL(std::numeric_limits<double>::min(),
                         mxAnalysis->getImreal(u"2.2250738585072014E-308"_ustr));

    // Subnormal values
    CPPUNIT_ASSERT_EQUAL(1E-308, mxAnalysis->getImreal(u"1E-308"_ustr));
    CPPUNIT_ASSERT_EQUAL(std::numeric_limits<double>::denorm_min(),
                         mxAnalysis->getImreal(u"4.9406564584124654E-324"_ustr));

    // Imaginary component
    CPPUNIT_ASSERT_EQUAL(std::numeric_limits<double>::denorm_min(),
                         mxAnalysis->getImaginary(u"4.9406564584124654E-324i"_ustr));

    // Values around the normal/subnormal boundary
    CPPUNIT_ASSERT_EQUAL(2.2250738585072014E-308,
                         mxAnalysis->getImreal(u"2.2250738585072014E-308"_ustr));

    CPPUNIT_ASSERT_EQUAL(2.2250738585072009E-308,
                         mxAnalysis->getImreal(u"2.2250738585072009E-308"_ustr));

    CPPUNIT_ASSERT_EQUAL(1E-323, mxAnalysis->getImreal(u"1E-323"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, test_imreal_outOfRange)
{
    // Overflow
    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u"1E309"_ustr), css::lang::IllegalArgumentException);

    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u"1E999"_ustr), css::lang::IllegalArgumentException);

    // Underflow
    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u"1E-324"_ustr),
                         css::lang::IllegalArgumentException);

    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u"1E-999"_ustr),
                         css::lang::IllegalArgumentException);

    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u"1.7976931348623159E308"_ustr),
                         css::lang::IllegalArgumentException);
}

CPPUNIT_TEST_FIXTURE(Test, test_imreal_imaginaryParsing)
{
    // Pure imaginary numbers
    CPPUNIT_ASSERT_EQUAL(1.0, mxAnalysis->getImaginary(u"i"_ustr));
    CPPUNIT_ASSERT_EQUAL(-1.0, mxAnalysis->getImaginary(u"-i"_ustr));
    CPPUNIT_ASSERT_EQUAL(1.0, mxAnalysis->getImaginary(u"+i"_ustr));
    CPPUNIT_ASSERT_EQUAL(1.0, mxAnalysis->getImaginary(u"j"_ustr));

    // Real and imaginary components
    CPPUNIT_ASSERT_EQUAL(1.0, mxAnalysis->getImreal(u"1+2i"_ustr));
    CPPUNIT_ASSERT_EQUAL(2.0, mxAnalysis->getImaginary(u"1+2i"_ustr));

    CPPUNIT_ASSERT_EQUAL(1.0, mxAnalysis->getImreal(u"1-2i"_ustr));
    CPPUNIT_ASSERT_EQUAL(-2.0, mxAnalysis->getImaginary(u"1-2i"_ustr));

    // Decimal components
    CPPUNIT_ASSERT_EQUAL(1.25, mxAnalysis->getImreal(u"1.25+2.5i"_ustr));
    CPPUNIT_ASSERT_EQUAL(2.5, mxAnalysis->getImaginary(u"1.25+2.5i"_ustr));

    CPPUNIT_ASSERT_EQUAL(1.25, mxAnalysis->getImreal(u"1,25+2,5i"_ustr));
    CPPUNIT_ASSERT_EQUAL(2.5, mxAnalysis->getImaginary(u"1,25+2,5i"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, test_imreal_invalidInput)
{
    // Empty and non-numeric strings
    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u""_ustr), css::lang::IllegalArgumentException);

    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u"abc"_ustr), css::lang::IllegalArgumentException);

    // Incomplete exponents
    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u"1E"_ustr), css::lang::IllegalArgumentException);

    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u"1E+"_ustr), css::lang::IllegalArgumentException);

    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u"1E-"_ustr), css::lang::IllegalArgumentException);

    // Repeated decimal separators
    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u"1.2.3"_ustr), css::lang::IllegalArgumentException);

    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u"1,2,3"_ustr), css::lang::IllegalArgumentException);

    // Unexpected trailing characters
    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u"1x"_ustr), css::lang::IllegalArgumentException);

    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u"1.5abc"_ustr),
                         css::lang::IllegalArgumentException);

    // Mixed decimal separators
    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u"1.2,3"_ustr), css::lang::IllegalArgumentException);

    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u"1,2.3"_ustr), css::lang::IllegalArgumentException);

    CPPUNIT_ASSERT_THROW(mxAnalysis->getImreal(u"1+1.#NANi"_ustr),
                         css::lang::IllegalArgumentException);

    CPPUNIT_ASSERT_THROW(mxAnalysis->getImaginary(u"1.#NAN+2i"_ustr),
                         css::lang::IllegalArgumentException);
}

CPPUNIT_TEST_FIXTURE(Test, test_imreal_signsAndSeparators)
{
    // Explicit signs
    CPPUNIT_ASSERT_EQUAL(1.5, mxAnalysis->getImreal(u"+1.5"_ustr));
    CPPUNIT_ASSERT_EQUAL(-1.5, mxAnalysis->getImreal(u"-1.5"_ustr));

    // Decimal separator without integer part
    CPPUNIT_ASSERT_EQUAL(0.5, mxAnalysis->getImreal(u".5"_ustr));
    CPPUNIT_ASSERT_EQUAL(-0.5, mxAnalysis->getImreal(u"-,5"_ustr));

    // Zero and trailing decimal separator
    CPPUNIT_ASSERT_EQUAL(0.0, mxAnalysis->getImreal(u"0."_ustr));
    CPPUNIT_ASSERT_EQUAL(1.0, mxAnalysis->getImreal(u"1,"_ustr));

    // Exponent signs
    CPPUNIT_ASSERT_EQUAL(1000.0, mxAnalysis->getImreal(u"1E+3"_ustr));
    CPPUNIT_ASSERT_EQUAL(0.001, mxAnalysis->getImreal(u"1E-3"_ustr));

    CPPUNIT_ASSERT(std::signbit(mxAnalysis->getImreal(u"-0"_ustr)));
}

CPPUNIT_TEST_FIXTURE(Test, test_imreal_exponentSyntax)
{
    // Decimal point at the end
    CPPUNIT_ASSERT_EQUAL(1.0, mxAnalysis->getImreal(u"1."_ustr));
    CPPUNIT_ASSERT_EQUAL(100.0, mxAnalysis->getImreal(u"1.e2"_ustr));

    // Decimal point at the beginning
    CPPUNIT_ASSERT_EQUAL(10.0, mxAnalysis->getImreal(u".1e2"_ustr));

    // Explicit exponent sign
    CPPUNIT_ASSERT_EQUAL(100.0, mxAnalysis->getImreal(u"1e+2"_ustr));
    CPPUNIT_ASSERT_EQUAL(0.01, mxAnalysis->getImreal(u"1e-2"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, test_imreal_leadingZerosAndLongExponent)
{
    // Leading zeros
    CPPUNIT_ASSERT_EQUAL(1.0, mxAnalysis->getImreal(u"000001"_ustr));
    CPPUNIT_ASSERT_EQUAL(0.125, mxAnalysis->getImreal(u"0000.125"_ustr));
    CPPUNIT_ASSERT_EQUAL(0.125, mxAnalysis->getImreal(u"125E-3"_ustr));

    // Long exponent with leading zeros
    CPPUNIT_ASSERT_EQUAL(100.0, mxAnalysis->getImreal(u"1E0002"_ustr));
    CPPUNIT_ASSERT_EQUAL(0.01, mxAnalysis->getImreal(u"1E-0002"_ustr));

    // Many significant digits
    CPPUNIT_ASSERT_EQUAL(1.2345678901234567,
                         mxAnalysis->getImreal(u"1.2345678901234567890123456789"_ustr));

    // Large integer with many leading zeros
    CPPUNIT_ASSERT_EQUAL(123456789.0, mxAnalysis->getImreal(u"000000000123456789"_ustr));
}

}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
