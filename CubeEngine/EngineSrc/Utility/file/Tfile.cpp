#include "Tfile.h"
#include "../log/Log.h"
#include "string.h"
#include <algorithm>
#include <cctype>
#include <direct.h>
#include <stdlib.h>
#include <stdio.h>
#include "Utility/log/Log.h"
#include "zip/zip.h"
#include <filesystem>
namespace tzw
{
Tfile * Tfile::m_instance = nullptr;
Tfile *Tfile::shared()
{
    if(!m_instance) m_instance = new Tfile();
    return m_instance;
}

Data Tfile::getData(std::string filename, bool forString)
{
    if (filename.empty())
        return Data::Null;

    Data data;
    if (!findFile(filename, &data, forString))
    {
        tlogError("Bad file :Get data from file %s failed", filename.c_str());
        abort();
    }
    return data;
}

namespace
{
bool readLooseFile(const std::filesystem::path& filePath, Data* data, bool forString)
{
    FILE* fp = nullptr;
    if (_wfopen_s(&fp, filePath.c_str(), forString ? L"rt" : L"rb") != 0)
        return false;

    if (data)
    {
        fseek(fp, 0, SEEK_END);
        const size_t size = ftell(fp);
        fseek(fp, 0, SEEK_SET);
        unsigned char* buffer = (unsigned char*)malloc(size + (forString ? 1 : 0));
        const size_t readSize = fread(buffer, sizeof(unsigned char), size, fp);
        if (forString)
            buffer[readSize] = '\0';
        data->fastSet(buffer, readSize);
    }
    fclose(fp);
    return true;
}

bool readPackageFile(zip_t* zip, const std::string& filename, Data* data, bool forString)
{
    if (zip_entry_open(zip, filename.c_str()) != 0)
        return false;

    if (data)
    {
        const size_t size = zip_entry_size(zip);
        unsigned char* buffer = (unsigned char*)malloc(size + (forString ? 1 : 0));
        const ssize_t readSize = zip_entry_noallocread(zip, buffer, size);
        if (readSize < 0)
        {
            zip_entry_close(zip);
            free(buffer);
            tlogError("Cannot read %s from package", filename.c_str());
            abort();
        }
        if (forString)
            buffer[readSize] = '\0';
        data->fastSet(buffer, readSize);
    }
    zip_entry_close(zip);
    return true;
}
}

bool Tfile::findFile(const std::string& filename, Data* data, bool forString)
{
    const std::filesystem::path filePath = std::filesystem::u8path(filename);
    if (filePath.is_absolute())
        return readLooseFile(filePath, data, forString);

    std::string cooked;
    std::string extension = getExtension(filename);
    for (char& c : extension)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if ((extension == "png" || extension == "jpg" || extension == "tga") &&
        ("/" + filePath.generic_u8string()).find("/UITexture/") == std::string::npos)
        cooked = getFileNameWithOutExtension(filename) + ".dds";

    // Cooking and packaging are independent. Try both names before the next search path.
    for (const SearchPath& path : m_searchPaths)
    {
        if (path.m_zip)
        {
            if (readPackageFile(path.m_zip, filename, data, forString))
                return true;
            if (cooked.empty() || !readPackageFile(path.m_zip, cooked, data, forString))
                continue;
        }
        else
        {
            if (readLooseFile(std::filesystem::u8path(path.m_path + filename), data, forString))
                return true;
            if (cooked.empty() || !readLooseFile(std::filesystem::u8path(path.m_path + cooked), data, forString))
                continue;
        }
        if (data)
            data->mangledForDDS = true;
        return true;
    }
    return false;
}

std::string Tfile::fullPathFromRelativeFile(const std::string &filename, const std::string &relativeFile)
{
    return relativeFile.substr(0, relativeFile.rfind('/')+1) + (filename);
}

void Tfile::findPreFix(const char *fileName, char *dst)
{
        int pos = -1;
        for(int i = 0;i<strlen(fileName);i++)
        {
            if(fileName[i]=='/')
            {
                pos = i;
            }
        }
        int j = 0;
        for(j = 0;j<=pos;j++)
        {
            dst[j] = fileName[j];
        }
        dst[j]='\0';
}

std::string Tfile::guessFileType(std::string filePath)
{
    std::string a(filePath);
    int pos = a.find_last_of('.');
    char tmp[100];
    int i = pos + 1;
    int j = 0;
    for(;filePath[i];i++,j++)
    {
        tmp[j] = filePath[i];
    }
    tmp[j] = '\0';
    return std::string(tmp);
}

void Tfile::clearSearchPaths()
{
    for (const SearchPath& path : m_searchPaths)
    {
        if (path.m_zip)
            zip_close(path.m_zip);
    }
    m_searchPaths.clear();
}

void Tfile::addSearchPath(const std::string& searchPath)
{
    if (searchPath.empty())
        return;

    m_searchPaths.push_back({searchPath, nullptr});
    if (searchPath.back() != '/' && searchPath.back() != '\\')
        m_searchPaths.back().m_path += '/';
}

std::string Tfile::getReleativePath(std::string filePath)
{
    std::string relativePath;
    for(auto i = filePath.rbegin ();i!=filePath.rend ();i++)
    {
        if((*i)=='/' ||(*i)=='\\' )
        {
            break;
        }else
        {
            relativePath.push_back (*i);
        }
    }
    std::reverse(relativePath.begin (),relativePath.end ());
    return relativePath;
}

std::string Tfile::getFolder(std::string filePath)
{
    return filePath.substr(0,filePath.rfind('/')+1);
}

std::vector<std::string> Tfile::getAbsolutlyFilePath(std::string filePath)
{
    std::vector<std::string> result;
    for (const SearchPath& path : m_searchPaths)
    {
        if (!path.m_zip)
            result.push_back(path.m_path + filePath);
    }
    return result;
}

std::string Tfile::toAbsFilePath(std::string filePath, std::string workingCpy)
{
	if(filePath[0] == '.' && filePath[1] == '/')
	{
		filePath.erase(0, 1);
	}
	workingCpy.append(filePath);
	return workingCpy;
}

void Tfile::addSearchZip(const std::string& zipPath)
{
    // The bundled miniz uses fopen_s for the archive path, not a UTF-8 Windows API.
    std::string nativePath;
    try
    {
        nativePath = std::filesystem::u8path(zipPath).string();
    }
    catch (const std::system_error&)
    {
        tlogError("Cannot represent package path in the system code page: %s", zipPath.c_str());
        return;
    }
    zip_t* zip = zip_open(nativePath.c_str(), 0, 'r');
    if (zip)
        m_searchPaths.push_back({zipPath, zip});
    else
        tlog("Asset package unavailable: %s", zipPath.c_str());
}

std::string Tfile::getExtension(std::string path)
{

	auto idx = path.rfind('.');

	if(idx != std::string::npos)
	{
	    return path.substr(idx+1);
	}
	else
	{
	    // No extension found
		return "";
	}
}

std::string Tfile::getFileNameWithOutExtension(std::string path)
{
	auto idx = path.rfind('.');

	if(idx != std::string::npos)
	{
	    return path.substr(0,idx);
	}
	else
	{
	    // No extension found
		return path;
	}
}

bool Tfile::isExist(std::string path)
{
    return !path.empty() && findFile(path, nullptr, false);
}

rapidjson::Document Tfile::getJsonObject(std::string filePath)
{
	rapidjson::Document doc;
	auto data = Tfile::shared()->getData(filePath, true);
	doc.Parse<rapidjson::kParseCommentsFlag | rapidjson::kParseTrailingCommasFlag>(data.getString().c_str());
	if (doc.HasParseError())
	{
		tlog("[error] get json data err! %s %d offset %d",
			filePath.c_str(),
			doc.GetParseError(),
			doc.GetErrorOffset());
		exit(1);
	}
	return doc;
}

Tfile::Tfile()
{

}

Tfile::~Tfile()
{
    clearSearchPaths();
}


}


