#ifndef TFILE_H
#define TFILE_H
#include <string>
#include <vector>
#include "Data.h"
#include "rapidjson/document.h"
struct zip_t;
namespace tzw
{
class Tfile
{
public:
    static Tfile * shared();
    Data getData(std::string filename, bool forString);
    std::string fullPathFromRelativeFile(const std::string &filename, const std::string &relativeFile);
    void findPreFix(const char * fileName, char * dst);
    std::string guessFileType(std::string filePath);
    void clearSearchPaths();
    void addSearchPath(const std::string& searchPath);
    std::string getReleativePath(std::string filePath);
    std::string getFolder(std::string filePath);
    std::vector<std::string> getAbsolutlyFilePath(std::string filePath);
	std::string toAbsFilePath(std::string filePath, std::string workingCpy);
    void addSearchZip(const std::string& zipPath);
	std::string getExtension(std::string path);
	std::string getFileNameWithOutExtension(std::string path);
	bool isExist(std::string path);
	rapidjson::Document getJsonObject(std::string filePath);
	~Tfile();
private:
    struct SearchPath
    {
        std::string m_path;
        zip_t* m_zip = nullptr;
    };

    Tfile();
    bool findFile(const std::string& filename, Data* data, bool forString);

    std::vector<SearchPath> m_searchPaths;
    static Tfile * m_instance;
};
}


#endif // TFILE_H
