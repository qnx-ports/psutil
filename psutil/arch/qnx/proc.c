/*
 * Copyright (c) 2026, Jay Loden, Giampaolo Rodola'. All rights reserved.
 * Use of this source code is governed by a BSD-style license that can be
 * found in the LICENSE file.
 */

#include <Python.h>
#include <sys/procfs.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sched.h>
#include <errno.h>
#include <sys/neutrino.h>

#include "../../arch/all/init.h"

PyObject *
psutil_proc_basic_info(PyObject *self, PyObject *args) {
    debug_process_t p_info;
    debug_thread_t t_info;
    int fd;
    char fn[PATH_MAX];
    int pid;

    if (!PyArg_ParseTuple(args, "i", &pid))
        return NULL;

    snprintf(fn, sizeof fn, "/proc/%d/as", pid);

    fd = open(fn, O_RDONLY);
    if (fd == NOFD) {
        // ENOENT: the process has exited, so /proc/<pid> is gone.
        if (errno == ENOENT)
            psutil_oserror_nsp("open");
        else
            psutil_oserror_ad("open");
        return NULL;
    }

    errno = devctl(fd, DCMD_PROC_INFO, &p_info, sizeof p_info, 0);
    if (errno != EOK) {
        psutil_oserror_ad("devctl -> DMCD_PROC_INFO");
        close(fd);
        return NULL;
    }

    t_info.tid = 1;
    errno = devctl(fd, DCMD_PROC_TIDSTATUS, &t_info, sizeof t_info, 0);
    if (errno != EOK) {
        psutil_oserror_ad("devctl -> DMCD_PROC_STATUS");
        close(fd);
        return NULL;
    }

    close(fd);

    return Py_BuildValue(
        "iKKKBiiiiiiB",
        p_info.parent,
        p_info.start_time,
        p_info.utime,
        p_info.stime,
        p_info.num_threads,
        p_info.uid,
        p_info.gid,
        p_info.euid,
        p_info.egid,
        p_info.suid,
        p_info.sgid,
        t_info.state
    );
}

PyObject *
psutil_proc_threads(PyObject *self, PyObject *args) {
    debug_thread_t t_info;
    int fd;
    char fn[PATH_MAX];
    int pid;
    int tid;
    PyObject *py_retlist = PyList_New(0);

    if (!PyArg_ParseTuple(args, "i", &pid))
        return NULL;

    snprintf(fn, sizeof fn, "/proc/%d/as", pid);

    fd = open(fn, O_RDONLY);
    if (fd == NOFD) {
        // ENOENT: the process has exited, so /proc/<pid> is gone.
        if (errno == ENOENT)
            psutil_oserror_nsp("open");
        else
            psutil_oserror_ad("open");
        return NULL;
    }

    t_info.tid = tid = 1;
    while (t_info.tid >= tid) {
        errno = devctl(fd, DCMD_PROC_TIDSTATUS, &t_info, sizeof t_info, 0);
        if (errno == ESRCH) {
            // we exhausted all the thread IDs
            break;
        }
        else if (errno != EOK) {
            psutil_oserror_ad("devctl -> DCMD_PROC_TIDSTATUS");
            goto error;
        }

        // we exhausted all the thread IDs
        if (t_info.tid < tid) {
            break;
        }

        if (PyList_Append(
                py_retlist, Py_BuildValue("(iK)", t_info.tid, t_info.sutime)
            ))
        {
            goto error;
        }

        tid = ++t_info.tid;

        if (t_info.flags & _NTO_PF_ZOMBIE) {
            continue;
        }
    }

    close(fd);
    return py_retlist;

error:
    close(fd);
    Py_XDECREF(py_retlist);
    return NULL;
}

// Get PID priority.
PyObject *
psutil_proc_priority_get(PyObject *self, PyObject *args) {
    pid_t pid;
    struct sched_param prio;

    if (!PyArg_ParseTuple(args, _Py_PARSE_PID, &pid))
        return NULL;

    if (sched_getparam(pid, &prio))
        return psutil_oserror();
    return Py_BuildValue("i", prio.sched_curpriority);
}


// Set PID priority.
PyObject *
psutil_proc_priority_set(PyObject *self, PyObject *args) {
    pid_t pid;
    int priority;
    struct sched_param prio;

    if (!PyArg_ParseTuple(args, _Py_PARSE_PID "i", &pid, &priority))
        return NULL;

    prio.sched_priority = SCHED_PRIO_LIMIT_SATURATE(priority);

    if (sched_setparam(pid, &prio))
        return psutil_oserror();

    Py_RETURN_NONE;
}
