// SPDX-License-Identifier: GPL-2.0
/*
 * Tell the modem of the Google Pixel 3 on which board it runs.
 *
 * The modem firmware picks its RF configuration from a record in shared
 * memory. Without it the modem boots, but stays in the "offline" operating
 * mode and refuses to go online.
 *
 * Based on the modemsmem driver of the vendor kernel,
 * Copyright (c) 2018 Google Inc.
 */

#include <linux/err.h>
#include <linux/io.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/soc/qcom/smem.h>
#include <linux/soc/qcom/socinfo.h>

#define SMEM_ID_VENDOR0			134
#define GOOGLE_MODEM_SMEM_VERSION	0x0

struct google_modem_smem {
	__le32 version;
	__le32 modem_flag;
	__le32 major_id;
	__le32 minor_id;
	__le32 subtype;
	__le32 platform;
	__le32 efs_magic;
	__le32 ftm_magic;
};

static int google_modem_smem_probe(struct platform_device *pdev)
{
	struct google_modem_smem rec = { };
	struct device *dev = &pdev->dev;
	struct socinfo *info;
	size_t size;
	void *smem;
	u32 ver;
	int ret;

	if (!qcom_smem_is_available())
		return -EPROBE_DEFER;

	info = qcom_smem_get(QCOM_SMEM_HOST_ANY, SMEM_HW_SW_BUILD_ID, &size);
	if (IS_ERR(info))
		return dev_err_probe(dev, PTR_ERR(info), "no socinfo\n");
	if (size < offsetofend(struct socinfo, hw_plat_subtype))
		return dev_err_probe(dev, -EINVAL, "socinfo is too short\n");

	ret = qcom_smem_alloc(QCOM_SMEM_HOST_ANY, SMEM_ID_VENDOR0, sizeof(rec));
	if (ret && ret != -EEXIST)
		return dev_err_probe(dev, ret, "cannot allocate the record\n");

	smem = qcom_smem_get(QCOM_SMEM_HOST_ANY, SMEM_ID_VENDOR0, &size);
	if (IS_ERR(smem))
		return dev_err_probe(dev, PTR_ERR(smem), "cannot get the record\n");
	if (size != sizeof(rec))
		return dev_err_probe(dev, -EINVAL, "record has %zu bytes\n", size);

	ver = le32_to_cpu(info->plat_ver);
	rec.version = cpu_to_le32(GOOGLE_MODEM_SMEM_VERSION);
	rec.major_id = cpu_to_le32((ver >> 16) & 0xff);
	rec.minor_id = cpu_to_le32(ver & 0xff);
	rec.subtype = info->hw_plat_subtype;
	rec.platform = info->hw_plat;
	memcpy_toio((void __iomem *)smem, &rec, sizeof(rec));

	dev_info(dev, "platform %u subtype %u version %u.%u\n",
		 le32_to_cpu(rec.platform), le32_to_cpu(rec.subtype),
		 (ver >> 16) & 0xff, ver & 0xff);

	return 0;
}

static const struct of_device_id google_modem_smem_of_match[] = {
	{ .compatible = "google,sdm845-modem-smem" },
	{ }
};
MODULE_DEVICE_TABLE(of, google_modem_smem_of_match);

static struct platform_driver google_modem_smem_driver = {
	.probe = google_modem_smem_probe,
	.driver = {
		.name = "google-modem-smem",
		.of_match_table = google_modem_smem_of_match,
	},
};
module_platform_driver(google_modem_smem_driver);

MODULE_DESCRIPTION("Board information for the Google Pixel 3 modem");
MODULE_LICENSE("GPL");
