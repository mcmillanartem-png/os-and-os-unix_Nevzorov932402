// SPDX-License-Identifier: GPL-2.0
/*
 * tsulab: длительные работы в собственной очереди workqueue.
 */
#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/atomic.h>
#include <linux/errno.h>
#include <linux/init.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/minmax.h>
#include <linux/module.h>
#include <linux/random.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/workqueue.h>

#define TSU_MAX_JOBS     64
#define TSU_MIN_STAGE_MS 1000u

static unsigned int jobs;
static unsigned int parallel;
static unsigned int steps;
static unsigned int step_ms;

module_param(jobs, uint, 0444);
MODULE_PARM_DESC(jobs, "Number of jobs, 1..64 (0 = random 3..6)");
module_param(parallel, uint, 0444);
MODULE_PARM_DESC(parallel, "Jobs running at the same time (0 = random 1..3)");
module_param(steps, uint, 0444);
MODULE_PARM_DESC(steps, "Stages in every job (0 = random 2..5)");
module_param(step_ms, uint, 0444);
MODULE_PARM_DESC(step_ms, "Duration of one stage in ms, >= 1000 (0 = random 1000..2000)");

enum tsu_job_state {
	JOB_WAITING,
	JOB_ACTIVE,
	JOB_COMPLETED,
	JOB_CANCELLED,
};

struct tsu_job {
	struct work_struct work;
	unsigned int id;
	unsigned int nr_stages;
	unsigned int stage_ms;
	atomic_t state;
};

static struct workqueue_struct *tsu_wq;
static struct tsu_job *job_table;
static unsigned int job_total;
static bool stopping;

static unsigned int tsu_random(unsigned int from, unsigned int to)
{
	return from + get_random_u32() % (to - from + 1);
}

/* Засыпаем на заданное время, не занимая процессор. */
static void tsu_sleep_ms(unsigned int ms)
{
	unsigned long left = msecs_to_jiffies(ms);

	while (left)
		left = schedule_timeout_interruptible(left);
}

static void tsu_job_fn(struct work_struct *work)
{
	struct tsu_job *job = container_of(work, struct tsu_job, work);
	unsigned int n;

	if (READ_ONCE(stopping)) {
		atomic_set(&job->state, JOB_CANCELLED);
		pr_info("job #%u dropped: unload in progress\n", job->id);
		return;
	}

	atomic_set(&job->state, JOB_ACTIVE);
	pr_info("job #%u begins: %u stages, %u ms each\n",
		job->id, job->nr_stages, job->stage_ms);

	for (n = 1; n <= job->nr_stages; n++) {
		pr_info("job #%u -> stage %u of %u\n",
			job->id, n, job->nr_stages);
		tsu_sleep_ms(job->stage_ms);
	}

	atomic_set(&job->state, JOB_COMPLETED);
	pr_info("job #%u done (%u of %u stages)\n",
		job->id, job->nr_stages, job->nr_stages);
}

static void tsu_job_setup(struct tsu_job *job, unsigned int id)
{
	job->id = id;
	job->nr_stages = steps ? steps : tsu_random(2, 5);
	job->stage_ms = step_ms ? max(step_ms, TSU_MIN_STAGE_MS)
				: tsu_random(1000, 2000);
	atomic_set(&job->state, JOB_WAITING);
	INIT_WORK(&job->work, tsu_job_fn);
}

static int __init tsulab_init(void)
{
	unsigned int i, limit;

	job_total = jobs ? min_t(unsigned int, jobs, TSU_MAX_JOBS)
			 : tsu_random(3, 6);
	limit = parallel ? min_t(unsigned int, parallel, WQ_MAX_ACTIVE)
			 : tsu_random(1, 3);

	job_table = kcalloc(job_total, sizeof(*job_table), GFP_KERNEL);
	if (!job_table)
		return -ENOMEM;

	tsu_wq = alloc_workqueue("tsulab_wq", WQ_UNBOUND, limit);
	if (!tsu_wq) {
		kfree(job_table);
		job_table = NULL;
		return -ENOMEM;
	}

	pr_info("Welcome to the Tomsk State University\n");
	pr_info("workqueue tsulab_wq ready: %u jobs, up to %u in parallel\n",
		job_total, limit);

	for (i = 0; i < job_total; i++) {
		struct tsu_job *job = &job_table[i];

		tsu_job_setup(job, i + 1);
		pr_info("job #%u enqueued (%u x %u ms)\n",
			job->id, job->nr_stages, job->stage_ms);
		queue_work(tsu_wq, &job->work);
	}

	/* Работы идут в потоках очереди, init возвращается сразу. */
	return 0;
}

static void __exit tsulab_exit(void)
{
	unsigned int i, completed = 0, cancelled = 0;

	pr_info("unload requested, stopping the queue\n");
	WRITE_ONCE(stopping, true);

	/*
	 * Не начатая работа снимается с очереди (true),
	 * уже выполняющаяся дорабатывает, и мы её дожидаемся.
	 */
	for (i = 0; i < job_total; i++)
		if (cancel_work_sync(&job_table[i].work))
			atomic_set(&job_table[i].state, JOB_CANCELLED);

	destroy_workqueue(tsu_wq);
	tsu_wq = NULL;

	for (i = 0; i < job_total; i++) {
		struct tsu_job *job = &job_table[i];

		if (atomic_read(&job->state) == JOB_COMPLETED) {
			completed++;
			pr_info("report: job #%u completed, %u/%u stages\n",
				job->id, job->nr_stages, job->nr_stages);
		} else {
			cancelled++;
			pr_info("report: job #%u cancelled, never started\n",
				job->id);
		}
	}

	pr_info("summary: %u total, %u completed, %u cancelled\n",
		job_total, completed, cancelled);

	kfree(job_table);
	job_table = NULL;
	pr_info("Tomsk State University forever!\n");
}

module_init(tsulab_init);
module_exit(tsulab_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Long-running jobs in a private Linux workqueue");
