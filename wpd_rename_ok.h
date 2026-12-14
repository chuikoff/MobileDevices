/* 0 is S_OK, 1 is S_FALSE. The file list shows ORIGINAL_FILE_NAME,
   so a write that only changes WPD_OBJECT_NAME still leaves a .part name. */
static int WpdOrigNameSet(long hr, long hrOrig)
{
	if ((int)hr==0)
		return 1;
	if ((int)hr==1 && (int)hrOrig>=0)
		return 1;
	return 0;
}
