#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/ktime.h>
#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>

/* Начало зимней сессии: 11.01.2027 00:00 по Томску (UTC+7) */
#define SESSION_START 1799600400LL

static struct proc_dir_entry *tsulab_entry;

static ssize_t tsulab_read(struct file *file, char __user *ubuf,
                           size_t len, loff_t *pos)
{
    time64_t now = ktime_get_real_seconds();
    time64_t left = now < SESSION_START ? SESSION_START - now : 0;
    char text[96];
    size_t size;

    /* Всё уже прочитано — сообщаем о конце файла */
    if (*pos != 0)
        return 0;

    size = scnprintf(text, sizeof(text),
                     "Until the winter session: %lld sec (~%lld days)\n",
                     (long long)left, (long long)(left / 86400));
    size = min(size, len);

    if (copy_to_user(ubuf, text, size))
        return -EFAULT;

    *pos += size;
    return size;
}

static const struct proc_ops tsulab_fops = {
    .proc_read = tsulab_read,
};

static int __init tsulab_init(void)
{
    tsulab_entry = proc_create("tsulab", 0444, NULL, &tsulab_fops);
    if (!tsulab_entry) {
        pr_err("tsulab: failed to create /proc/tsulab\n");
        return -ENOMEM;
    }

    pr_info("Welcome to the Tomsk State University\n");
    return 0;
}

static void __exit tsulab_exit(void)
{
    proc_remove(tsulab_entry);
    pr_info("Tomsk State University forever!\n");
}

module_init(tsulab_init);
module_exit(tsulab_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("TSU lab: /proc/tsulab shows time left until the session");
