#ifndef KEEP_FILE_H
#define KEEP_FILE_H

struct ReplaceAct {
	int unpark;
	int drop_temp;
	int drop_backup;
};

/* stat_kind 0 means the info call failed, not that the file is gone. */
static int PhotoDeleteOk(int remove_err, int stat_kind)
{
	(void)stat_kind;
	return remove_err==0;
}

/* park_ok: the old file was renamed aside.
   move_ok: the new file has the destination name.
   unpark_ok: the old file was renamed back, or that step was not needed.
   Old bytes are removed only when the new file has the destination name.
   The temp file stays if the old file could not be moved back. */
static void ReplaceDrops(int park_ok, int move_ok, int unpark_ok, struct ReplaceAct* a)
{
	a->unpark=park_ok && !move_ok;
	a->drop_backup=park_ok && move_ok;
	if (move_ok)
		a->drop_temp=0;
	else if (park_ok && !unpark_ok)
		a->drop_temp=0;
	else
		a->drop_temp=1;
}

/* A failed or skipped child blocks deleting the folder. */
static int AfcDirDeleteOk(int child_blocked)
{
	return child_blocked ? 0 : 1;
}

#endif
