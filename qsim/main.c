// SPDX-License-Identifier: GPL-2.0-only
/*
 * qsim - a simulated DAC -> analog channel -> ADC signal chain for IIO.
 *
 * qsim is an IIO "software device": instances are created from userspace
 * through configfs, like the in-tree iio_dummy driver:
 *
 *   modprobe qsim backend=1
 *   mkdir /sys/kernel/config/iio/devices/qsim/qsim0
 *
 * Each instance registers two IIO devices that share one state:
 *   qsim0      ADC side: DAC mirror, loopback and ADC channels, the sysfs
 *              knobs, the triggers and (with backend=1) a kfifo buffer
 *   qsim0-dac  DAC side: out_voltageN_dac_raw
 */

#include "qsim.h"

#if LINUX_VERSION_CODE < KERNEL_VERSION(6, 16, 0)
#error "qsim needs Linux 6.16 or newer (hrtimer_setup, iio_push_to_buffers_with_ts)"
#endif

int backend = QSIM_BUF_KFIFO;
module_param(backend, int, 0444);
MODULE_PARM_DESC(backend, "Buffer backend: 0 = none (sysfs only), 1 = kfifo (default)");

static void qsim_init_state(struct qsim_state *st)
{
	int i;

	mutex_init(&st->lock);

	st->sample_rate_hz = 1000000;
	st->adc_sample_rate_hz = 0;	/* 0 = same as sample_rate_hz */
	st->resolution_bits = QSIM_RESOLUTION_BITS;

	st->loopback_gain_milli = QSIM_GAIN_MILLI_DEFAULT;
	st->resample_mode = QSIM_RESAMPLE_HOLD;
	st->resample_step_fp = QSIM_RESAMPLE_FP_ONE;

	for (i = 0; i < QSIM_NUM_CHANNELS; i++)
		st->mode[i] = QSIM_MODE_LOOPBACK;

	st->operating_mode = QSIM_OP_MODE_SINGLE;

	hrtimer_setup(&st->timer, qsim_timer_trigger_callback,
		      CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	st->timer_period = ns_to_ktime(NSEC_PER_MSEC);

	st->quantum_decay_time_ns = 1000000;
	st->quantum_noise_level = 100;

	st->adc_gain_milli = QSIM_GAIN_MILLI_DEFAULT;
	st->adc_lsb_step = 1;

	st->ramp_freq_hz = 1000;
	st->sine_freq_hz = 1000;
	st->timestamp_mode = QSIM_TS_MODE_VIRTUAL;

	st->batch_buffer_size = QSIM_BATCH_SIZE_DEFAULT;
	st->batch_num_slots = QSIM_BATCH_SLOTS_DEFAULT;
	st->batch_fill_slot = -1;
	st->batch_drain_slot = -1;
}

/*
 * The iio_sw_device embeds the configfs group, and configfs drops its last
 * reference to that group *after* ->remove() returns (configfs_rmdir ->
 * device_drop_group -> ->remove(), then config_item_put()). Freeing it in
 * remove is a use-after-free, so free it from the item's release hook.
 */
static void qsim_swd_release(struct config_item *item)
{
	kfree(container_of(to_config_group(item), struct iio_sw_device, group));
}

static struct configfs_item_operations qsim_item_ops = {
	.release = qsim_swd_release,
};

static const struct config_item_type qsim_type = {
	.ct_item_ops = &qsim_item_ops,
	.ct_owner = THIS_MODULE,
};

static struct iio_trigger *qsim_alloc_trigger(struct iio_dev *adc_dev,
					      const char *suffix)
{
	struct iio_trigger *trig;

	trig = iio_trigger_alloc(NULL, "%s-%s", adc_dev->name, suffix);
	if (!trig)
		return NULL;

	trig->ops = &qsim_trigger_ops;
	iio_trigger_set_drvdata(trig, adc_dev);
	return trig;
}

static void qsim_free_triggers(struct qsim_state *st)
{
	struct iio_trigger **trigs[] = {
		&st->trigger, &st->timer_trigger, &st->ext_trigger,
	};
	int i;

	for (i = 0; i < ARRAY_SIZE(trigs); i++) {
		if (*trigs[i]) {
			iio_trigger_free(*trigs[i]);
			*trigs[i] = NULL;
		}
	}
}

static int qsim_register_triggers(struct qsim_state *st)
{
	int ret;

	ret = iio_trigger_register(st->trigger);
	if (ret)
		return ret;
	ret = iio_trigger_register(st->timer_trigger);
	if (ret)
		goto err_trigger;
	ret = iio_trigger_register(st->ext_trigger);
	if (ret)
		goto err_timer;
	return 0;

err_timer:
	iio_trigger_unregister(st->timer_trigger);
err_trigger:
	iio_trigger_unregister(st->trigger);
	return ret;
}

static void qsim_unregister_triggers(struct qsim_state *st)
{
	iio_trigger_unregister(st->ext_trigger);
	iio_trigger_unregister(st->timer_trigger);
	iio_trigger_unregister(st->trigger);
}

static void qsim_stop_timer(struct qsim_state *st)
{
	WRITE_ONCE(st->timer_running, false);
	hrtimer_cancel(&st->timer);
}

static void qsim_free_state(struct qsim_state *st)
{
	mutex_lock(&st->lock);
	qsim_batch_free_locked(st);
	kvfree(st->pattern_table);
	kvfree(st->pattern_staging);
	mutex_unlock(&st->lock);
	mutex_destroy(&st->lock);
	kfree(st);
}

static struct iio_dev *qsim_alloc_iio(struct qsim_state *st, bool is_adc,
				      const char *name)
{
	struct iio_dev *indio_dev;
	struct qsim_dev *qdev;

	indio_dev = iio_device_alloc(NULL, sizeof(*qdev));
	if (!indio_dev)
		return NULL;

	qdev = qsim_dev_from_indio(indio_dev);
	qdev->state = st;
	qdev->is_adc = is_adc;

	indio_dev->name = kstrdup(name, GFP_KERNEL);
	if (!indio_dev->name) {
		iio_device_free(indio_dev);
		return NULL;
	}
	indio_dev->modes = INDIO_DIRECT_MODE;
	return indio_dev;
}

static void qsim_free_iio(struct iio_dev *indio_dev)
{
	if (!indio_dev)
		return;
	kfree(indio_dev->name);
	iio_device_free(indio_dev);
}

static struct iio_sw_device *qsim_probe(const char *name)
{
	struct iio_dev *adc_dev = NULL, *dac_dev = NULL;
	struct iio_sw_device *swd;
	struct qsim_state *st;
	char *dac_name;
	int ret;

	if (backend != QSIM_BUF_NONE && backend != QSIM_BUF_KFIFO)
		return ERR_PTR(-EINVAL);

	swd = kzalloc(sizeof(*swd), GFP_KERNEL);
	st = kzalloc(sizeof(*st), GFP_KERNEL);
	dac_name = kasprintf(GFP_KERNEL, "%s-dac", name);
	if (!swd || !st || !dac_name) {
		kfree(dac_name);
		kfree(st);
		kfree(swd);
		return ERR_PTR(-ENOMEM);
	}
	qsim_init_state(st);

	adc_dev = qsim_alloc_iio(st, true, name);
	dac_dev = qsim_alloc_iio(st, false, dac_name);
	if (!adc_dev || !dac_dev) {
		ret = -ENOMEM;
		goto err_free_iio;
	}
	st->adc_indio = adc_dev;
	st->dac_indio = dac_dev;

	adc_dev->info = &qsim_adc_info;
	adc_dev->channels = qsim_adc_channels;
	adc_dev->num_channels = qsim_num_adc_channels;

	dac_dev->info = &qsim_dac_info;
	dac_dev->channels = qsim_dac_channels;
	dac_dev->num_channels = qsim_num_dac_channels;

	if (backend == QSIM_BUF_KFIFO) {
		st->trigger = qsim_alloc_trigger(adc_dev, "trigger");
		st->timer_trigger = qsim_alloc_trigger(adc_dev, "timer");
		st->ext_trigger = qsim_alloc_trigger(adc_dev, "ext");
		if (!st->trigger || !st->timer_trigger || !st->ext_trigger) {
			ret = -ENOMEM;
			goto err_free_triggers;
		}

		adc_dev->available_scan_masks = qsim_scan_masks;
		ret = iio_triggered_buffer_setup(adc_dev, NULL,
						 qsim_trigger_handler, NULL);
		if (ret)
			goto err_free_triggers;
		st->buffer_setup = true;
		/*
		 * Room for a useful burst before userspace has to read; it can
		 * still be changed through buffer/length while disabled.
		 */
		adc_dev->buffer->length = QSIM_KFIFO_BUFFER_DEFAULT;

		ret = qsim_register_triggers(st);
		if (ret)
			goto err_cleanup_buffer;

		/* Default trigger; the IIO core drops this reference on free. */
		adc_dev->trig = iio_trigger_get(st->trigger);
	}

	ret = iio_device_register(adc_dev);
	if (ret)
		goto err_unregister_triggers;

	ret = iio_device_register(dac_dev);
	if (ret)
		goto err_unregister_adc;

	ret = qsim_create_bin_attrs(adc_dev);
	if (ret)
		goto err_unregister_dac;

	swd->device = adc_dev;
	iio_swd_group_init_type_name(swd, name, &qsim_type);
	kfree(dac_name);
	return swd;

err_unregister_dac:
	iio_device_unregister(dac_dev);
err_unregister_adc:
	iio_device_unregister(adc_dev);
err_unregister_triggers:
	if (st->buffer_setup)
		qsim_unregister_triggers(st);
err_cleanup_buffer:
	if (st->buffer_setup)
		iio_triggered_buffer_cleanup(adc_dev);
err_free_triggers:
	qsim_free_triggers(st);
err_free_iio:
	qsim_free_iio(dac_dev);
	qsim_free_iio(adc_dev);
	kfree(dac_name);
	qsim_free_state(st);
	kfree(swd);
	return ERR_PTR(ret);
}

static int qsim_remove(struct iio_sw_device *swd)
{
	struct iio_dev *adc_dev = swd->device;
	struct qsim_state *st = qsim_state_from_indio(adc_dev);

	/* Stop the only asynchronous source of trigger events first. */
	qsim_stop_timer(st);

	qsim_remove_bin_attrs(adc_dev);
	iio_device_unregister(st->dac_indio);
	iio_device_unregister(adc_dev);	/* also disables a running buffer */

	if (st->buffer_setup) {
		qsim_unregister_triggers(st);
		iio_triggered_buffer_cleanup(adc_dev);
	}

	qsim_free_iio(st->dac_indio);
	qsim_free_iio(adc_dev);		/* drops the default-trigger ref */
	qsim_free_triggers(st);
	qsim_free_state(st);
	/* swd itself is freed by qsim_swd_release() once configfs lets go. */
	return 0;
}

static const struct iio_sw_device_ops qsim_sw_ops = {
	.probe = qsim_probe,
	.remove = qsim_remove,
};

static struct iio_sw_device_type qsim_sw_type = {
	.name = "qsim",
	.owner = THIS_MODULE,
	.ops = &qsim_sw_ops,
};

module_iio_sw_device_driver(qsim_sw_type);

MODULE_AUTHOR("Carlin");
MODULE_DESCRIPTION("qsim: simulated DAC/loopback/ADC signal chain for IIO");
MODULE_LICENSE("GPL");
