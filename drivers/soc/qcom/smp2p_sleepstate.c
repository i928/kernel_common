// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2014-2019, The Linux Foundation. All rights reserved.
 *
 * Tell the sensor DSP over SMP2P whether the application processor is awake.
 *
 * The "remote_proc_state" sensor of the DSP firmware only comes up when this
 * SMP2P entry exists. Firmware with Google's context hub crashes without it.
 */

#include <linux/delay.h>
#include <linux/err.h>
#include <linux/interrupt.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/pm_wakeup.h>
#include <linux/soc/qcom/smem_state.h>
#include <linux/suspend.h>

#define PROC_AWAKE		BIT(12)
#define WAKEUP_MS		200

struct smp2p_sleepstate {
	struct device *dev;
	struct qcom_smem_state *state;
	struct notifier_block nb;
};

static int sleepstate_pm_notifier(struct notifier_block *nb,
				  unsigned long event, void *unused)
{
	struct smp2p_sleepstate *ss = container_of(nb, struct smp2p_sleepstate, nb);

	switch (event) {
	case PM_SUSPEND_PREPARE:
		qcom_smem_state_update_bits(ss->state, PROC_AWAKE, 0);
		/* Tuned based on SMP2P latencies */
		usleep_range(10000, 10500);
		break;
	case PM_POST_SUSPEND:
		qcom_smem_state_update_bits(ss->state, PROC_AWAKE, PROC_AWAKE);
		break;
	}

	return NOTIFY_DONE;
}

static irqreturn_t smp2p_sleepstate_handler(int irq, void *data)
{
	struct smp2p_sleepstate *ss = data;

	pm_wakeup_event(ss->dev, WAKEUP_MS);

	return IRQ_HANDLED;
}

static int smp2p_sleepstate_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct smp2p_sleepstate *ss;
	unsigned int bit;
	int irq, ret;

	ss = devm_kzalloc(dev, sizeof(*ss), GFP_KERNEL);
	if (!ss)
		return -ENOMEM;

	ss->dev = dev;
	platform_set_drvdata(pdev, ss);

	ss->state = devm_qcom_smem_state_get(dev, NULL, &bit);
	if (IS_ERR(ss->state))
		return dev_err_probe(dev, PTR_ERR(ss->state), "no SMP2P state\n");

	irq = platform_get_irq(pdev, 0);
	if (irq < 0)
		return irq;

	device_init_wakeup(dev, true);

	ret = devm_request_threaded_irq(dev, irq, NULL, smp2p_sleepstate_handler,
					IRQF_ONESHOT, "smp2p_sleepstate", ss);
	if (ret)
		return dev_err_probe(dev, ret, "cannot request the interrupt\n");

	qcom_smem_state_update_bits(ss->state, PROC_AWAKE, PROC_AWAKE);

	ss->nb.notifier_call = sleepstate_pm_notifier;
	ss->nb.priority = INT_MAX;

	return register_pm_notifier(&ss->nb);
}

static void smp2p_sleepstate_remove(struct platform_device *pdev)
{
	struct smp2p_sleepstate *ss = platform_get_drvdata(pdev);

	unregister_pm_notifier(&ss->nb);
}

static const struct of_device_id smp2p_sleepstate_of_match[] = {
	{ .compatible = "qcom,smp2p-sleepstate" },
	{ }
};
MODULE_DEVICE_TABLE(of, smp2p_sleepstate_of_match);

static struct platform_driver smp2p_sleepstate_driver = {
	.probe = smp2p_sleepstate_probe,
	.remove = smp2p_sleepstate_remove,
	.driver = {
		.name = "smp2p_sleepstate",
		.of_match_table = smp2p_sleepstate_of_match,
	},
};
module_platform_driver(smp2p_sleepstate_driver);

MODULE_DESCRIPTION("Qualcomm SMP2P sleep state driver");
MODULE_LICENSE("GPL");
