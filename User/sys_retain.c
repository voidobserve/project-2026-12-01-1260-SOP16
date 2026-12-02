#include "sys_retain.h"
#include "user_config.h"

/* 最近一次读到的有效槽的序号（用来决定下次写哪一块） */
static u16 sys_retain_last_seq = 0;
static bit sys_retain_valid = 0;           // 读到了可用的恢复数据
static sys_retain_slot_t sys_retain_cache; // 读到的那一份（省得每次再解析）

/* 槽的绝对地址 → xdata 指针 */
static sys_retain_slot_t xdata *slot_a(void)
{
    return (sys_retain_slot_t xdata *)SYS_RETAIN_SLOT_A_ADDR;
}

static sys_retain_slot_t xdata *slot_b(void)
{
    return (sys_retain_slot_t xdata *)SYS_RETAIN_SLOT_B_ADDR;
}

/* 累加和校验（覆盖除 crc 以外的全部字节） */
static u8 slot_crc(const sys_retain_slot_t xdata *s)
{
    const u8 xdata *p = (const u8 xdata *)s;
    u8 i;
    u8 sum = 0;

    for (i = 0; i < (u8)(sizeof(sys_retain_slot_t) - 1); i++) {
        sum += p[i];
    }
    return sum;
}

static u8 slot_is_valid(const sys_retain_slot_t xdata *s)
{
    if (SYS_RETAIN_MAGIC != s->magic || SYS_RETAIN_MAGIC_INV != s->magic_inv) {
        return 0;
    }
    return (slot_crc(s) == s->crc) ? 1 : 0;
}

/* 序号比较：u16 回绕也成立（差值落在半量程内） */
static u8 slot_newer(u16 a, u16 b)
{
    return ((u16)(a - b) < 0x8000) ? 1 : 0;
}

void sys_retain_init(void)
{
    u8 va;
    u8 vb;
    const sys_retain_slot_t xdata *src;

    sys_retain_valid = 0;
    sys_retain_last_seq = 0;

    va = slot_is_valid(slot_a());
    vb = slot_is_valid(slot_b());
    src = 0;

    if (va && vb) {
        // 两块都有效：取序号较新的那块
        src = slot_newer(slot_a()->seq, slot_b()->seq) ? slot_a() : slot_b();
    } else if (va) {
        src = slot_a();
    } else if (vb) {
        src = slot_b();
    }

    if (0 == src) {
        return; // 两块都无效：当作冷上电，调用方会走缓启动
    }

    sys_retain_cache.magic = SYS_RETAIN_MAGIC;
    sys_retain_cache.magic_inv = SYS_RETAIN_MAGIC_INV;
    sys_retain_cache.seq = src->seq;
    sys_retain_cache.duty0 = src->duty0;
    sys_retain_cache.duty1 = src->duty1;
    sys_retain_cache.request0 = src->request0;
    sys_retain_cache.request1 = src->request1;
    sys_retain_cache.lamp_on = src->lamp_on;

    // 范围兜底：数据虽然校验通过，也要在合法范围内才敢用
    if (sys_retain_cache.duty0 > MAX_PWM_DUTY || sys_retain_cache.duty1 > MAX_PWM_DUTY ||
        sys_retain_cache.request0 > MAX_PWM_DUTY || sys_retain_cache.request1 > MAX_PWM_DUTY ||
        sys_retain_cache.lamp_on > 1) {
        return;
    }

    sys_retain_last_seq = sys_retain_cache.seq;
    sys_retain_valid = 1;
}

u8 sys_retain_is_valid(void)
{
    return sys_retain_valid;
}

u8 sys_retain_get(sys_retain_slot_t *out)
{
    if (0 == sys_retain_valid) {
        return 0;
    }
    *out = sys_retain_cache;
    return 1;
}

void sys_retain_save(const sys_retain_slot_t *in)
{
    sys_retain_slot_t xdata *dst;
    u8 va;
    u8 vb;
    u16 seq;

    // 先更新内存里的那份，保证读回来是一致的
    sys_retain_cache = *in;
    seq = sys_retain_last_seq + 1;

    /*
        挑"序号较旧"的那块写：
            两块都有效 → 写较旧的那块，写完它就变成最新的，另一块仍然完整；
            只有一块有效 → 写无效的那块，绝不覆盖唯一有效的数据；
            两块都无效   → 写槽 A。
    */
    va = slot_is_valid(slot_a());
    vb = slot_is_valid(slot_b());

    if (va && vb) {
        dst = slot_newer(slot_a()->seq, slot_b()->seq) ? slot_b() : slot_a();
    } else if (va) {
        dst = slot_b();
    } else {
        dst = slot_a();
    }

    /*
        写入顺序：先写数据、最后写 crc。
        这样即使写到一半被复位/断电打断，这一块的 crc 也对不上 → 判定无效，
        另一块（上一秒的）仍然可用。
    */
    dst->magic = SYS_RETAIN_MAGIC;
    dst->magic_inv = SYS_RETAIN_MAGIC_INV;
    dst->seq = seq;
    dst->duty0 = in->duty0;
    dst->duty1 = in->duty1;
    dst->request0 = in->request0;
    dst->request1 = in->request1;
    dst->lamp_on = in->lamp_on;
    dst->crc = slot_crc(dst);

    sys_retain_last_seq = seq;
    sys_retain_cache.seq = seq;
    sys_retain_cache.crc = dst->crc;
    sys_retain_valid = 1;
}

#if USE_MY_DEBUG
/* 调试用：不校验，直接把槽里的原始内容读出来 */
void sys_retain_read_raw(u8 slot, sys_retain_slot_t *out, u8 *crc_ok)
{
    const sys_retain_slot_t xdata *s = (0 == slot) ? slot_a() : slot_b();

    out->magic = s->magic;
    out->magic_inv = s->magic_inv;
    out->seq = s->seq;
    out->duty0 = s->duty0;
    out->duty1 = s->duty1;
    out->request0 = s->request0;
    out->request1 = s->request1;
    out->lamp_on = s->lamp_on;
    out->crc = s->crc;
    *crc_ok = slot_is_valid(s);
}
#endif // USE_MY_DEBUG
