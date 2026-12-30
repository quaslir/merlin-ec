// SPDX-License-Identifier: GPL-2.0-only
#include <linux/init.h>
#include <linux/module.h>
#include <linux/printk.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Daniil");
MODULE_DESCRIPTION("Merlin embedded controller driver");

static int __init merlin_ec_init(void)
{
	pr_info("merlin_ec: loaded\n");
	return 0;
}

static void __exit merlin_ec_exit(void)
{
	pr_info("merlin_ec: unloaded\n");
}

module_init(merlin_ec_init);
module_exit(merlin_ec_exit);
