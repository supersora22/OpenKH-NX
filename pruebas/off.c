#include <switch.h>
#include <sys/stat.h>
#include <dirent.h>
#include <stddef.h>
#include <fcntl.h>
const unsigned long OFFS[]={sizeof(struct stat),offsetof(struct stat,st_mode),offsetof(struct stat,st_size),offsetof(struct stat,st_blksize),sizeof(DIR),offsetof(DIR,fileData),offsetof(struct dirent,d_type),offsetof(struct dirent,d_name),sizeof(PadState),offsetof(PadState,buttons_cur),offsetof(PadState,buttons_old),O_CREAT,O_TRUNC,O_RDWR,O_WRONLY,O_APPEND,HidNpadButton_A,HidNpadButton_B,HidNpadButton_X,HidNpadButton_Y,HidNpadButton_L,HidNpadButton_R,HidNpadButton_ZL,HidNpadButton_ZR,HidNpadButton_Plus,HidNpadButton_Minus,HidNpadButton_AnyUp,HidNpadButton_AnyDown,HidNpadButton_AnyLeft,HidNpadButton_AnyRight};
