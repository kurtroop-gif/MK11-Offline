/* Grant read access only on the validated profile path. Never close an extra
 * database descriptor after SQLite has started taking POSIX locks. Failure
 * to change permissions must not block game login on a restricted mount. */
static void readable76(const char *path,int directory) {
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0) return;
    struct stat st;
    mode_t mode=directory?0755:0644;
    if(!fstat(fd,&st) && (directory ? S_ISDIR(st.st_mode) :
       (S_ISREG(st.st_mode) && st.st_nlink<=1 && st.st_ino && st.st_dev)) &&
       (st.st_mode&0777)!=mode) (void)fchmod(fd,mode);
    close(fd);
}
