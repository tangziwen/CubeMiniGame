#ifndef TZW_SHADERMGR_H
#define TZW_SHADERMGR_H
#include <map>
#include <string>
#include "ShaderProgram.h"
#include "../Engine/EngineDef.h"

namespace tzw {

struct shaderInfo
{
    uint32_t mutationFlag;
    ShaderSource vs, fs, tcs, tes;

    bool operator==(const shaderInfo& other) const
    {
        return mutationFlag == other.mutationFlag && vs == other.vs && fs == other.fs &&
            tcs == other.tcs && tes == other.tes;
    }
};

struct KeyHasher
{
    std::size_t operator()(const shaderInfo& key) const
    {
        std::size_t hash = key.mutationFlag;
        const auto combine = [&](const std::string& value)
        {
            hash ^= std::hash<std::string>{}(value) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        };
        for(const auto* stage : {&key.vs, &key.fs, &key.tcs, &key.tes})
        {
            combine(stage->path);
            combine(stage->entry);
        }
        return hash;
    }
};

class ShaderMgr : public Singleton<ShaderMgr>
{
public:
    ShaderProgram * getByPath(uint32_t mutationFlag, const ShaderSource& vs, const ShaderSource& fs,
        const ShaderSource& tcs = {}, const ShaderSource& tes = {});
	void reloadAllShaders();
	void addMacro(std::string macroName, std::string value);
	std::map<std::string,std::string> m_macros;
	ShaderMgr();
private:
    std::unordered_map<shaderInfo,ShaderProgram*, KeyHasher> m_pool;
	
};

} // namespace tzw

#endif // TZW_SHADERMGR_H
