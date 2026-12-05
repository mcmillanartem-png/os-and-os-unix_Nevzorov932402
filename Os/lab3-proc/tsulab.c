#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/ktime.h>
#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>

static struct proc_dir_entry *proc_file;

static ssize_t tsulab_read(struct file *file, char __user *buffer,
                           size_t count, loff_t *offset)
{
    const time64_t session_start = 1799600400; /* 11.01.2027 00:00, UTC+7 */
    time64_t now = ktime_get_real_seconds();
    char message[64];
    size_t length;

    if (*offset != 0)
        return 0;

    length = scnprintf(message, sizeof(message), "Seconds until session: %lld\n",
                       (long long)(now < session_start ? session_start - now : 0));
    length = min(length, count);

    if (copy_to_user(buffer, message, length))
        return -EFAULT;

    *offset += length;
    return length;
}

static const struct proc_ops tsulab_ops = {
    .proc_read = tsulab_read,
};

static int __init tsulab_init(void)
{
    proc_file = proc_create("tsulab", 0444, NULL, &tsulab_ops);
    if (!proc_file)
        return -ENOMEM;

    pr_info("Welcome to the Tomsk State University\n");
    return 0;
}

static void __exit tsulab_exit(void)
{
    proc_remove(proc_file);
    pr_info("Tomsk State University forever!\n");
}

module_init(tsulab_init);
module_exit(tsulab_exit);
MODULE_LICENSE("GPL");
