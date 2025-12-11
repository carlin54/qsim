// SPDX-License-Identifier: GPL-2.0-only

#include "qsim.h"

MODULE_AUTHOR("Carlin");
MODULE_DESCRIPTION("Quantum signal simulator (IIO dummy driver)");
MODULE_LICENSE("GPL v2");

int backend = QSIM_BUF_KFIFO;
module_param(backend, int, 0444);
MODULE_PARM_DESC(backend, "0 = none, 1 = kfifo, 2 = dma");

static int qsim_init_device(struct iio_dev *indio_dev)
{
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    int i, j;

    pt_debug("start\n");

    mutex_init(&st->lock);

    st->sample_rate_hz = 1000000;
    st->adc_sample_rate_hz = st->sample_rate_hz;
    st->resolution_bits = 12;  
    st->buffer_len = QSIM_KFIFO_BUFFER_DEFAULT;

    st->loopback_delay_samples = 0;
    st->loopback_gain_milli = QSIM_GAIN_MILLI_DEFAULT;
    st->loopback_noise_snr_db = 0;
    st->loopback_distortion_ppm = 0;
    st->resample_mode = QSIM_RESAMPLE_HOLD;
    st->resample_step_fp = QSIM_RESAMPLE_FP_ONE;

    for (i = 0; i < QSIM_NUM_CHANNELS; i++) {
        st->mode[i] = QSIM_MODE_LOOPBACK;
        st->dac_raw[i] = 0;
        st->dac_prev_raw[i] = 0;
        st->loopback_raw[i] = 0;
        st->loopback_prev[i] = 0;
        st->adc_raw[i] = 0;
        st->resample_phase_fp[i] = 0;
        st->delay_pos[i] = 0;
        for (j = 0; j < QSIM_MAX_DELAY_SAMPLES; j++) {
            st->delay_buf[i][j] = 0;
        }
    }

    st->operating_mode = QSIM_OP_MODE_SINGLE;

    st->buffer = NULL;
    st->dac_buffer = NULL;
    st->trigger = NULL;
    st->timer_trigger = NULL;
    st->ext_trigger = NULL;
    hrtimer_init(&st->timer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
    st->timer.function = qsim_timer_trigger_callback;
    st->timer_running = false;
    st->timer_period = ktime_set(0, 1000000); 
    st->ext_trigger_enabled = false;
    st->ext_trigger_count = 0;
    
    st->buffer_overflow_count = 0;
    st->buffer_watermark_hits = 0;
    st->buffer_watermark = st->buffer_len / 2;
    
    st->sync_start_pending = false;
    st->sync_trigger_sequence = 0;
    st->sync_aligned = false;
    
    st->capture_samples = 0;
    st->capture_count = 0;
    st->capture_active = false;
    
    st->active_scan_mask = 0;
    st->active_dac_scan_mask = 0;
    
    st->pattern_table = NULL;
    st->pattern_length = 0;
    st->pattern_repeat = 0;
    st->pattern_pos = 0;
    
    st->quantum_decay_time_ns = 1000000;
    st->quantum_noise_level = 100;
    for (i = 0; i < QSIM_NUM_CHANNELS; i++) {
        st->quantum_state[i] = 0;
    }

    st->adc_gain_milli = QSIM_ADC_GAIN_MILLI_DEFAULT;
    st->adc_offset_lsb = 0;
    st->adc_noise_snr_db = 0;
    st->adc_lsb_step = 1;

    st->sample_index = 0;
    st->ramp_freq_hz = 1000;
    st->sine_freq_hz = 1000;

    st->timestamp_mode = QSIM_TS_MODE_VIRTUAL;
    st->virtual_timestamp_ns = 0;

    st->batch_buffer_size = 1000;
    st->batch_num_slots = QSIM_DEFAULT_BATCH_SLOTS;
    st->batch_write_slot = 0;
    st->batch_read_slot = 0;
    st->batch_ready_count = 0;
    st->batch_sequence = 0;
    st->batch_slots = NULL;

    pt_debug("end\n");
    return 0;
}

static int qsim_set_trigger_state(struct iio_trigger *trig, bool state)
{
    pt_debug("trigger state -> %d\n", state);
    return 0;
}

const struct iio_trigger_ops qsim_trigger_ops = {
    .set_trigger_state = qsim_set_trigger_state,
    .validate_device = iio_trigger_validate_own_device,
};


static const struct config_item_type qsim_type = {
    .ct_owner = THIS_MODULE,
};

static struct iio_sw_device *qsim_probe(const char *name)
{
    struct iio_sw_device *swd;
    struct iio_dev *adc_dev = NULL, *dac_dev = NULL;
    struct qsim_dev *adc_ctx, *dac_ctx;
    struct qsim_state *st = NULL;
    int ret = 0;
    struct device *parent = NULL;
    char dac_name[64];

    pt_debug("start\n");

    swd = kzalloc(sizeof(*swd), GFP_KERNEL);
    if (!swd) {
        pt_debug("err: swd alloc failed ret=%d\n", ret);
        return ERR_PTR(-ENOMEM);
    }

    pt_debug("1\n");

    st = kzalloc(sizeof(*st), GFP_KERNEL);
    if (!st) {
        ret = -ENOMEM;
        pt_debug("err: core alloc failed ret=%d\n", ret);
        goto error_free_swd;
    }

    pt_debug("2\n");
    adc_dev = iio_device_alloc(parent, sizeof(*adc_ctx));
    if (!adc_dev) {
        ret = -ENOMEM;
        pt_debug("err: adc_dev alloc failed ret=%d\n", ret);
        goto error_free_core;
    }
    pt_debug("3\n");
    adc_ctx = qsim_dev_from_indio(adc_dev);
    adc_ctx->is_adc = true;
    adc_ctx->state = st;
    st->adc_indio = adc_dev;
    pt_debug("4\n");
    ret = qsim_init_device(adc_dev);
    pt_debug("5\n");
    if (ret) {
        pt_debug("err: device init failed ret=%d\n", ret);
        goto error_free_adc;
    }

    adc_dev->name = kstrdup(name, GFP_KERNEL);
    if (!adc_dev->name) {
        ret = -ENOMEM;
        pt_debug("err: adc name alloc failed ret=%d\n", ret);
        goto error_free_adc;
    }
    pt_debug("6\n");
    adc_dev->info = &qsim_info;
    adc_dev->channels = qsim_adc_channels;
    adc_dev->num_channels = qsim_num_adc_channels;
    adc_dev->modes = INDIO_DIRECT_MODE;

    st->buffer = NULL;
    st->adc_buffer_setup = false;
    pt_debug("7\n");
    switch (backend) {
        case QSIM_BUF_NONE:
            break;
        case QSIM_BUF_KFIFO:
            adc_dev->modes |= INDIO_BUFFER_SOFTWARE | INDIO_BUFFER_TRIGGERED;
            break;
        case QSIM_BUF_DMA:
            adc_dev->modes |= INDIO_BUFFER_HARDWARE | INDIO_BUFFER_TRIGGERED;
            break;
        default:
            ret = -EINVAL;
            pt_debug("err: invalid backend ret=%d\n", ret);
            goto error_free_adc_name;
    }
    pt_debug("8\n");

    if (backend != QSIM_BUF_NONE) {
        pt_debug("8: about to allocate trigger\n");
        st->trigger = iio_trigger_alloc(&adc_dev->dev, "%s-trigger", adc_dev->name);
        if (!st->trigger) {
            ret = -ENOMEM;
            pt_debug("err: trigger alloc failed ret=%d\n", ret);
            goto error_free_buffer;
        }
        pt_debug("8: trigger allocated successfully\n");
        st->trigger->dev.parent = &adc_dev->dev;
        st->trigger->ops = &qsim_trigger_ops;
        iio_trigger_set_drvdata(st->trigger, adc_dev);
        pt_debug("8: trigger set driver data successfully\n");
        
        st->timer_trigger = iio_trigger_alloc(&adc_dev->dev, "%s-timer", adc_dev->name);
        if (st->timer_trigger) {
            st->timer_trigger->dev.parent = &adc_dev->dev;
            st->timer_trigger->ops = &qsim_trigger_ops;
            iio_trigger_set_drvdata(st->timer_trigger, adc_dev);
        }
        
        st->ext_trigger = iio_trigger_alloc(&adc_dev->dev, "%s-ext", adc_dev->name);
        if (st->ext_trigger) {
            st->ext_trigger->dev.parent = &adc_dev->dev;
            st->ext_trigger->ops = &qsim_trigger_ops;
            iio_trigger_set_drvdata(st->ext_trigger, adc_dev);
        }
    }

    pt_debug("8: about to allocate DAC device\n");

    dac_dev = iio_device_alloc(parent, sizeof(*dac_ctx));
    if (!dac_dev) {
        ret = -ENOMEM;
        pt_debug("err: dac_dev alloc failed ret=%d\n", ret);
        goto error_cleanup_triggers_only;
    }
    pt_debug("8: DAC device allocated successfully\n");
    dac_ctx = qsim_dev_from_indio(dac_dev);
    dac_ctx->is_adc = false;
    dac_ctx->state = st;
    st->dac_indio = dac_dev;

    pt_debug("9\n");
    snprintf(dac_name, sizeof(dac_name), "%s-dac", name);
    dac_dev->name = kstrdup(dac_name, GFP_KERNEL);
    if (!dac_dev->name) {
        ret = -ENOMEM;
        pt_debug("err: dac name alloc failed ret=%d\n", ret);
        goto error_free_dac;
    }

    dac_dev->info = &qsim_info;
    dac_dev->channels = qsim_dac_channels;
    dac_dev->num_channels = qsim_num_dac_channels;
    dac_dev->modes = INDIO_DIRECT_MODE;
    
    pt_debug("10\n");

    if (backend != QSIM_BUF_NONE) {
        pt_debug("10: setting up ADC triggered buffer\n");
        ret = iio_triggered_buffer_setup(adc_dev, NULL,
                                         qsim_trigger_handler, NULL);
        if (ret) {
            pt_debug("err: ADC triggered buffer setup failed ret=%d\n", ret);
            goto error_free_dac_name;
        }
        st->buffer = adc_dev->buffer;
        st->adc_buffer_setup = true;
        
        pt_debug("10: setting up DAC triggered buffer\n");
        ret = iio_triggered_buffer_setup(dac_dev, NULL,
                                         qsim_dac_trigger_handler, NULL);
        if (ret) {
            pt_debug("err: DAC triggered buffer setup failed ret=%d\n", ret);
            goto error_cleanup_adc_buffer;
        }
        st->dac_buffer = dac_dev->buffer;
        st->dac_buffer_setup = true;
    }

    pt_debug("11\n");

    ret = iio_device_register(adc_dev);
    if (ret) {
        pt_debug("err: adc device register failed ret=%d\n", ret);
        goto error_cleanup_dac_buffer;
    }

    pt_debug("12\n");
    ret = iio_device_register(dac_dev);
    if (ret) {
        pt_debug("err: dac device register failed ret=%d\n", ret);
        goto error_unregister_adc;
    }

    pt_debug("13\n");
    
    if (backend != QSIM_BUF_NONE) {
        pt_debug("13: registering main trigger\n");
        ret = iio_trigger_register(st->trigger);
        if (ret) {
            pt_debug("err: main trigger register failed ret=%d\n", ret);
            goto error_unregister_dac;
        }
        
        adc_dev->trig = iio_trigger_get(st->trigger);
        
        if (st->timer_trigger) {
            pt_debug("13: registering timer trigger\n");
            if (iio_trigger_register(st->timer_trigger)) {
                iio_trigger_free(st->timer_trigger);
                st->timer_trigger = NULL;
            }
        }
        
        if (st->ext_trigger) {
            pt_debug("13: registering ext trigger\n");
            if (iio_trigger_register(st->ext_trigger)) {
                iio_trigger_free(st->ext_trigger);
                st->ext_trigger = NULL;
            }
        }
    }

    pt_debug("14\n");

    swd->device = adc_dev;
    
    pt_debug("about to call iio_swd_group_init_type_name for %s\n", name);
    iio_swd_group_init_type_name(swd, name, &qsim_type);
    pt_debug("iio_swd_group_init_type_name completed for %s\n", name);

    pt_debug("end\n");
    return swd;

error_unregister_dac:
    iio_device_unregister(dac_dev);
error_unregister_adc:
    iio_device_unregister(adc_dev);
error_cleanup_dac_buffer:
    if (backend != QSIM_BUF_NONE && st->dac_buffer_setup) {
        iio_triggered_buffer_cleanup(dac_dev);
        st->dac_buffer = NULL;
        st->dac_buffer_setup = false;
    }
error_cleanup_adc_buffer:
    if (backend != QSIM_BUF_NONE && st->adc_buffer_setup) {
        iio_triggered_buffer_cleanup(adc_dev);
        st->buffer = NULL;
        st->adc_buffer_setup = false;
    }
error_free_dac_name:
    kfree(dac_dev->name);
error_free_dac:
    iio_device_free(dac_dev);
error_cleanup_triggers_only:
    if (backend != QSIM_BUF_NONE) {
        if (st->ext_trigger) {
            iio_trigger_free(st->ext_trigger);
            st->ext_trigger = NULL;
        }
        if (st->timer_trigger) {
            if (st->timer_running)
                hrtimer_cancel(&st->timer);
            iio_trigger_free(st->timer_trigger);
            st->timer_trigger = NULL;
        }
        if (st->trigger) {
            iio_trigger_free(st->trigger);
            st->trigger = NULL;
        }
    }
error_free_buffer:
error_free_adc_name:
    kfree(adc_dev->name);
error_free_adc:
    iio_device_free(adc_dev);
error_free_core:
    kfree(st);
error_free_swd:
    kfree(swd);
    pt_debug("end: returning error %d\n", ret);
    return ERR_PTR(ret);
}

static int qsim_remove(struct iio_sw_device *swd)
{
    struct iio_dev *indio_dev = swd->device;
    struct qsim_state *st = qsim_state_from_indio(indio_dev);
    int i;

    pt_debug("start\n");

    if (backend != QSIM_BUF_NONE) {
        if (st->timer_running) {
            pt_debug("remove: canceling timer\n");
            hrtimer_cancel(&st->timer);
            st->timer_running = false;
        }
    }
    
    if (backend != QSIM_BUF_NONE) {
        if (st->ext_trigger) {
            pt_debug("remove: unregister ext_trigger\n");
            iio_trigger_unregister(st->ext_trigger);
        }
        if (st->timer_trigger) {
            pt_debug("remove: unregister timer_trigger\n");
            iio_trigger_unregister(st->timer_trigger);
        }
        if (st->trigger) {
            pt_debug("remove: unregister main trigger\n");
            iio_trigger_unregister(st->trigger);
        }
    }

    if (st->dac_indio) {
        pt_debug("remove: unregister dac_indio\n");
        iio_device_unregister(st->dac_indio);
    }

    if (st->adc_indio) {
        pt_debug("remove: unregister adc_indio\n");
        iio_device_unregister(st->adc_indio);
    }

    if (backend != QSIM_BUF_NONE) {
        if (st->dac_indio && st->dac_buffer_setup) {
            pt_debug("remove: cleanup DAC triggered buffer\n");
            iio_triggered_buffer_cleanup(st->dac_indio);
            st->dac_buffer_setup = false;
            st->dac_buffer = NULL;
        }
        if (st->adc_indio && st->adc_buffer_setup) {
            pt_debug("remove: cleanup ADC triggered buffer\n");
            iio_triggered_buffer_cleanup(st->adc_indio);
            st->adc_buffer_setup = false;
            st->buffer = NULL;
        }
    }

    if (backend != QSIM_BUF_NONE) {
        st->ext_trigger = NULL;
        st->timer_trigger = NULL;
        st->trigger = NULL;
    }

    if (st->dac_indio) {
        pt_debug("remove: free dac_indio->name\n");
        kfree(st->dac_indio->name);
        pt_debug("remove: free dac_indio device\n");
        iio_device_free(st->dac_indio);
        st->dac_indio = NULL;
    }

    if (st->adc_indio) {
        pt_debug("remove: free adc_indio->name\n");
        kfree(st->adc_indio->name);
        pt_debug("remove: free adc_indio device\n");
        iio_device_free(st->adc_indio);
        st->adc_indio = NULL;
    }

    if (st->pattern_table) {
        pt_debug("remove: free pattern_table\n");
        kfree(st->pattern_table);
        st->pattern_table = NULL;
    }

    if (st->batch_slots) {
        pt_debug("remove: free batch slots\n");
        for (i = 0; i < (int)st->batch_num_slots; i++) {
            if (st->batch_slots[i].input_buffer) {
                pt_debug("remove: free batch input buffer slot %d\n", i);
                kfree(st->batch_slots[i].input_buffer);
                st->batch_slots[i].input_buffer = NULL;
            }
            if (st->batch_slots[i].output_buffer) {
                pt_debug("remove: free batch output buffer slot %d\n", i);
                kfree(st->batch_slots[i].output_buffer);
                st->batch_slots[i].output_buffer = NULL;
            }
        }
        pt_debug("remove: free batch_slots array\n");
        kfree(st->batch_slots);
        st->batch_slots = NULL;
    }

    pt_debug("remove: free state\n");
    kfree(st);

    pt_debug("end\n");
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

