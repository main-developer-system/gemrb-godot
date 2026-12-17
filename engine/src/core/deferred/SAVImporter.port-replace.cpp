#include "FileCache.h"

// replaces: int SAVImporter::AddToSaveGame(
// GemRB's, with the name written from our std::string filename (GemRB's is a path
// string whose begin() is a char pointer)
int SAVImporter::AddToSaveGame(DataStream* str, DataStream* uncompressed)
{
	size_t fnlen = uncompressed->filename.length() + 1;
	strpos_t declen = uncompressed->Size();
	str->WriteScalar<size_t, ieDword>(fnlen);
	str->Write(uncompressed->filename.c_str(), fnlen);
	str->WriteScalar<strpos_t, ieDword>(declen);
	//baaah, we dump output right in the stream, we get the compressed length
	//only after the compressed data was written
	ieDword complen = 0xcdcdcdcd; //placeholder
	strpos_t Pos = str->GetPos(); //storing the stream position
	str->WriteDword(complen);

	PluginHolder<Compressor> comp = MakePluginHolder<Compressor>(PLUGIN_COMPRESSION_ZLIB);
	comp->Compress(str, uncompressed);

	//writing compressed length (calculated)
	strpos_t Pos2 = str->GetPos();
	complen = ieDword(Pos2 - Pos - sizeof(ieDword)); //calculating the compressed stream size
	str->Seek(Pos, GEM_STREAM_START); //going back to the placeholder
	str->WriteDword(complen); //updating size
	str->Seek(Pos2, GEM_STREAM_START); //resuming work
	return GEM_OK;
}
