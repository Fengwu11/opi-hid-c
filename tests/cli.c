/* Linux integration test. Both outputs go to private raw PTYs, never USB. */
#define _DEFAULT_SOURCE
#include <assert.h>
#include <fcntl.h>
#include <pty.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int channel(const char *name)
{
    char path[128];
    struct termios opts;
    int master, slave;
    assert(!openpty(&master,&slave,path,NULL,NULL));
    assert(!tcgetattr(slave,&opts));
    cfmakeraw(&opts);
    assert(!tcsetattr(slave,TCSANOW,&opts));
    assert(!setenv(name,path,1));
    assert(!fcntl(master,F_SETFD,FD_CLOEXEC));
    assert(!fcntl(slave,F_SETFD,FD_CLOEXEC));
    assert(!fcntl(master,F_SETFL,O_NONBLOCK));
    /* Keep the slave open until the test process exits. */
    return master;
}

static void expect(int fd, const uint8_t *want, size_t len)
{
    uint8_t data[256];
    size_t pos=0;
    while (pos<len) {
        ssize_t n=read(fd,data+pos,sizeof(data)-pos);
        assert(n>0);
        pos+=(size_t)n;
    }
    assert(pos==len && !memcmp(want,data,len));
}

static void command(const char *op, const char *a, const char *b)
{
    pid_t pid=fork();
    assert(pid>=0);
    if (!pid) {
        execl("./build/hidtest","hidtest",op,a,b,(char *)NULL);
        _exit(127);
    }
    int status;
    assert(waitpid(pid,&status,0)==pid && WIFEXITED(status) && WEXITSTATUS(status)==0);
}

int main(void)
{
    int k=channel("KVM_KBD"), m=channel("KVM_MOUSE");
    command("click","left",NULL);
    expect(k,(uint8_t[8]){0},8);
    expect(m,(uint8_t[8]){1},8);
    command("wheel","-2",NULL);
    expect(k,(uint8_t[8]){0},8);
    expect(m,(uint8_t[8]){0,0,0,254},8);
    command("move","-50","100");
    expect(k,(uint8_t[8]){0},8);
    expect(m,(uint8_t[8]){0,206,100},8);
    command("type","A5?",NULL);
    expect(k,(uint8_t[56]){2,0,4,[18]=34,[32]=2,[34]=56},56);
    expect(m,(uint8_t[4]){0},4);
    puts("OK: PTY capture of click, wheel, move, type and releases");
    return 0;
}
