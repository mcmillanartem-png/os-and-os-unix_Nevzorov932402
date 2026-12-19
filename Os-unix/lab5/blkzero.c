// SPDX-License-Identifier: GPL-2.0
/*
 * blkzero — блочное устройство, работающее как /dev/zero:
 * поддерживается только чтение, весь буфер запроса заполняется нулями.
 * Запросы обслуживаются синхронно прямо в .queue_rq.
 */
#include <linux/blk-mq.h>
#include <linux/highmem.h>
#include <linux/module.h>

#define ZDEV_NAME      "blkzero"
#define ZDEV_QDEPTH    16
#define SECTORS_PER_MB (1024 * 1024 / SECTOR_SIZE)

static unsigned int size_mb = 1;
module_param(size_mb, uint, 0444);
MODULE_PARM_DESC(size_mb, "Размер устройства в МиБ (по умолчанию 1)");

static struct zdev {
    struct blk_mq_tag_set tag_set;
    struct gendisk *disk;
} zdev;

static blk_status_t zdev_queue_rq(struct blk_mq_hw_ctx *hctx,
                                  const struct blk_mq_queue_data *bd)
{
    struct request *rq = bd->rq;
    struct req_iterator iter;
    struct bio_vec bvec;

    blk_mq_start_request(rq);

    if (req_op(rq) != REQ_OP_READ) {
        blk_mq_end_request(rq, BLK_STS_IOERR);
        return BLK_STS_OK;
    }

    /* Каждый сегмент запроса — кусок страницы; обнуляем его целиком */
    rq_for_each_segment(bvec, rq, iter)
        memzero_page(bvec.bv_page, bvec.bv_offset, bvec.bv_len);

    blk_mq_end_request(rq, BLK_STS_OK);
    return BLK_STS_OK;
}

static const struct blk_mq_ops zdev_mq_ops = {
    .queue_rq = zdev_queue_rq,
};

static const struct block_device_operations zdev_fops = {
    .owner = THIS_MODULE,
};

static int __init zdev_init(void)
{
    struct gendisk *disk;
    int err;

    if (!size_mb) {
        pr_err(ZDEV_NAME ": size_mb должен быть больше 0\n");
        return -EINVAL;
    }

    err = blk_mq_alloc_sq_tag_set(&zdev.tag_set, &zdev_mq_ops,
                                  ZDEV_QDEPTH, 0);
    if (err)
        return err;

    disk = blk_mq_alloc_disk(&zdev.tag_set, NULL, &zdev);
    if (IS_ERR(disk)) {
        err = PTR_ERR(disk);
        goto out_tags;
    }

    disk->fops = &zdev_fops;
    disk->flags |= GENHD_FL_NO_PART;
    strscpy(disk->disk_name, ZDEV_NAME);
    set_capacity(disk, (sector_t)size_mb * SECTORS_PER_MB);
    set_disk_ro(disk, true);

    err = add_disk(disk);
    if (err)
        goto out_disk;

    zdev.disk = disk;
    pr_info(ZDEV_NAME ": /dev/%s готово, %u МиБ\n", disk->disk_name, size_mb);
    return 0;

out_disk:
    put_disk(disk);
out_tags:
    blk_mq_free_tag_set(&zdev.tag_set);
    return err;
}

static void __exit zdev_exit(void)
{
    del_gendisk(zdev.disk);
    put_disk(zdev.disk);
    blk_mq_free_tag_set(&zdev.tag_set);
    pr_info(ZDEV_NAME ": выгружен\n");
}

module_init(zdev_init);
module_exit(zdev_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Read-only block device that returns zeroes, like /dev/zero");
