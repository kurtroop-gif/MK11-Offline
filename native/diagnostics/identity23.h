/* Single worker, single SQLite handle. Reap only after SQLite releases locks. */
static int held23[32];
static unsigned used23,peak23;
static int is_profile23(const char *path) {
    const char *leaf=strrchr(path,'/');
    return !strcmp(leaf?leaf+1:path,"profile.db");
}
static int sample23(const char *path,struct stat *st) {
    if(used23>=sizeof held23/sizeof held23[0]) {
        probe_log("FD23 capacity reached\n");
        errno=EMFILE;
        return -1;
    }
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0) return -1;
    held23[used23++]=fd;
    if(used23>peak23) peak23=used23;
    if(fstat(fd,st)) return -1;
    if(!S_ISREG(st->st_mode) || !st->st_ino) {errno=EIO; return -1;}
    return 0;
}
static int stat23(const char *path,struct stat *st) {
    return is_profile23(path)?sample23(path,st):stat(path,st);
}
static int lstat23(const char *path,struct stat *st) {
    return is_profile23(path)?sample23(path,st):checked_stat(path,st);
}
void reap23(void) {
    if(!used23) return;
    if(db) {
        int lock=-1;
        if(!sqlite3_get_autocommit(db) ||
           sqlite3_file_control(db,"main",SQLITE_FCNTL_LOCKSTATE,&lock)!=SQLITE_OK ||
           lock!=SQLITE_LOCK_NONE) return;
    }
    static unsigned rounds;
    unsigned count=used23;
    while(used23) if(close(held23[--used23])!=0) probe_log("FD23 close failed\n");
    if(++rounds<=4 || rounds%128==0) {
        char line[112];
        snprintf(line,sizeof line,"FD23 rounds=%u released=%u peak=%u\n",rounds,count,peak23);
        probe_log(line);
    }
}
