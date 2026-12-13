// SPDX-License-Identifier: GPL-2.0-only
/*
 * qsim triggers and the buffered capture path.
 *
 * qsim registers three IIO triggers on the ADC device:
 *   <name>-trigger  software trigger, fired by writing trigger_fire
 *   <name>-timer    periodic trigger driven by an hrtimer
 *   <name>-ext      simulated external trigger input (ext_trigger_fire)
 *
 * Whichever one is selected as current_trigger, each firing clocks the
 * signal chain once and pushes a scan into the IIO buffer.
 */

#include "qsim.h"

/* Caller holds st->lock. */
void qsim_push_scan(struct qsim_state *st, struct qsim_scan *scan)
{
	int ret;

	if (!st->buffer_setup || !iio_buffer_enabled(st->adc_indio))
		return;

	ret = iio_push_to_buffers_with_ts(st->adc_indio, scan, sizeof(*scan),
					  scan->timestamp);
	if (ret)
		st->buffer_overflow_count++;
}

/*
 * Bottom half of every trigger attached to the ADC device. Runs in a
 * kernel thread (or nested in the context that fired the trigger), so it
 * may sleep and take st->lock.
 */
irqreturn_t qsim_trigger_handler(int irq, void *p)
{
	struct iio_poll_func *pf = p;
	struct iio_dev *indio_dev = pf->indio_dev;
	struct qsim_state *st = qsim_state_from_indio(indio_dev);
	struct qsim_scan scan = { };

	mutex_lock(&st->lock);

	if (st->sync_start_pending) {
		st->sync_start_pending = false;
		st->sync_trigger_sequence++;
		st->capture_count = 0;
		st->capture_active = st->capture_samples > 0;
	}

	if (st->capture_samples > 0) {
		if (!st->capture_active || st->capture_count >= st->capture_samples) {
			st->capture_active = false;
			goto out;
		}
		if (++st->capture_count >= st->capture_samples)
			st->capture_active = false;
	}

	qsim_clock_chain_locked(st, &scan);
	qsim_push_scan(st, &scan);
out:
	mutex_unlock(&st->lock);
	iio_trigger_notify_done(indio_dev->trig);
	return IRQ_HANDLED;
}

static bool qsim_trigger_is_ours(struct qsim_state *st, struct iio_trigger *trig)
{
	return trig && (trig == st->trigger || trig == st->timer_trigger ||
			trig == st->ext_trigger);
}

/*
 * trigger_process_scan: clock the chain once in SINGLE mode. If a buffer
 * is running on one of our triggers, go through that trigger so the scan
 * lands in the buffer; otherwise just update the *_raw values.
 */
int qsim_trigger_scan(struct iio_dev *indio_dev)
{
	struct qsim_state *st = qsim_state_from_indio(indio_dev);
	struct iio_dev *adc = st->adc_indio;
	struct iio_trigger *trig = NULL;
	struct qsim_scan scan = { };

	mutex_lock(&st->lock);
	if (st->operating_mode != QSIM_OP_MODE_SINGLE) {
		mutex_unlock(&st->lock);
		return -EBUSY;
	}

	if (st->buffer_setup && iio_buffer_enabled(adc) &&
	    qsim_trigger_is_ours(st, adc->trig))
		trig = adc->trig;
	else
		qsim_clock_chain_locked(st, &scan);
	mutex_unlock(&st->lock);

	/* Process context: run the trigger's consumers synchronously. */
	if (trig)
		iio_trigger_poll_nested(trig);
	return 0;
}

void qsim_fire_trigger(struct iio_dev *indio_dev)
{
	struct qsim_state *st = qsim_state_from_indio(indio_dev);

	if (st->trigger)
		iio_trigger_poll_nested(st->trigger);
}

/*
 * hrtimer callback: hard-IRQ context. It must not sleep, so it uses
 * iio_trigger_poll(), which defers the consumers to their IRQ threads.
 * (Calling iio_trigger_poll_nested() here, which runs the consumers -- and
 * their mutex_lock() -- directly, is a "scheduling while atomic" bug.)
 */
enum hrtimer_restart qsim_timer_trigger_callback(struct hrtimer *timer)
{
	struct qsim_state *st = container_of(timer, struct qsim_state, timer);

	if (!READ_ONCE(st->timer_running) || !st->timer_trigger)
		return HRTIMER_NORESTART;

	iio_trigger_poll(st->timer_trigger);
	hrtimer_forward_now(timer, st->timer_period);
	return HRTIMER_RESTART;
}

static int qsim_set_trigger_state(struct iio_trigger *trig, bool state)
{
	qsim_dbg("%s -> %d\n", trig->name, state);
	return 0;
}

/* Only the qsim ADC device that owns a trigger may use it. */
static int qsim_trigger_validate_device(struct iio_trigger *trig,
					struct iio_dev *indio_dev)
{
	return iio_trigger_get_drvdata(trig) == indio_dev ? 0 : -EINVAL;
}

const struct iio_trigger_ops qsim_trigger_ops = {
	.set_trigger_state = qsim_set_trigger_state,
	.validate_device = qsim_trigger_validate_device,
};
