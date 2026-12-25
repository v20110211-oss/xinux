#ifndef XINUX_ERROR_H
#define XINUX_ERROR_H
/* 全局错误模型：0 成功，负值为错误。任何子系统不得返回正错误码。 */
typedef int xstatus_t;

#define XOK            0
#define XE_INVAL      (-1)
#define XE_NOMEM      (-2)
#define XE_NOENT      (-3)
#define XE_EXIST      (-4)
#define XE_BUSY       (-5)
#define XE_PERM       (-6)
#define XE_DENY       (-7)
#define XE_NOSYS      (-8)
#define XE_IO         (-9)
#define XE_FAULT      (-10)
#define XE_AGAIN      (-11)
#define XE_TIMEDOUT   (-12)
#define XE_NOSPC      (-13)
#define XE_RANGE      (-14)
#define XE_STATE      (-15)
#define XE_QUOTA      (-16)
#define XE_INTEGRITY  (-17)
#define XE_RO         (-18)
#endif
