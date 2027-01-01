// SPDX-License-Identifier: GPL-2.0-only
/* KUnit tests, run with tools/kunit.sh */
#include <kunit/test.h>
#include <linux/device/driver.h>
#include <linux/spi/spi.h>
#include "merlin_ec.h"

/* Example: the driver is built into the test kernel and registered. */
static void merlin_ec_test_driver_registered(struct kunit *test)
{
	KUNIT_EXPECT_NOT_NULL(test, driver_find("merlin_ec", &spi_bus_type));
}

static struct kunit_case merlin_ec_test_cases[] = {
	KUNIT_CASE(merlin_ec_test_driver_registered),
	{}
};

static struct kunit_suite merlin_ec_test_suite = {
	.name = "merlin_ec",
	.test_cases = merlin_ec_test_cases,
};
kunit_test_suite(merlin_ec_test_suite);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("KUnit tests for the Merlin embedded controller driver");
