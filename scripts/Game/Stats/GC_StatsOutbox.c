//! Shared verified publication protocol for historical batches.
class GC_StatsOutbox
{
	//------------------------------------------------------------------------------------------------
	static bool WriteReady(string path)
	{
		FileHandle marker = FileIO.OpenFile(path, FileMode.WRITE);
		if (!marker)
			return false;
		int written = marker.Write("ready");
		marker.Close();
		// Once the marker is closed the uploader may consume it immediately; do not read it back.
		return written == 5;
	}

	//------------------------------------------------------------------------------------------------
	static bool WriteVerified(string path, string value)
	{
		return WritePayload(path, value) && VerifyPayload(path, value);
	}

	//! On success, awaitingReadback means staged. Keep the revision immutable until the marker is published.
	static bool PublishPending(string path, string value, bool deferReadback, inout bool awaitingReadback)
	{
		if (!awaitingReadback)
		{
			if (!WritePayload(path, value))
				return false;
			if (deferReadback)
			{
				awaitingReadback = true;
				return true;
			}
		}
		awaitingReadback = false;
		return VerifyPayload(path, value) && WriteReady(path + ".ready");
	}

	static bool WritePayload(string path, string value)
	{
		FileHandle file = FileIO.OpenFile(path, FileMode.WRITE);
		if (!file)
			return false;
		int written = file.Write(value);
		file.Close();
		return written == value.Length();
	}

	static bool VerifyPayload(string path, string value)
	{
		FileHandle file = FileIO.OpenFile(path, FileMode.READ);
		if (!file)
			return false;
		string actual;
		int read;
		if (file.GetLength() == value.Length())
			read = file.Read(actual, value.Length());
		else
			read = -1;
		file.Close();
		return read == value.Length() && actual == value;
	}

}
