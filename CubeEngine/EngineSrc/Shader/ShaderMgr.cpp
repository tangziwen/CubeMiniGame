#include "ShaderMgr.h"
#include "Utility/log/Log.h"
#include "Engine/Engine.h"
namespace tzw {

ShaderProgram *ShaderMgr::getByPath(uint32_t mutationFlag, const ShaderSource& vs, const ShaderSource& fs,
        const ShaderSource& tcs, const ShaderSource& tes)
{
    shaderInfo info{mutationFlag, vs, fs, tcs, tes};
    auto result = m_pool.find(info);
    if(result != m_pool.end()) return result->second;

    auto* shader = new ShaderProgram(mutationFlag, vs, fs, tcs, tes);
    m_pool.emplace(std::move(info), shader);
    return shader;
}

void ShaderMgr::reloadAllShaders()
{
	for(auto i : m_pool)
	{
		i.second->reload();
	}
}

void ShaderMgr::addMacro(std::string macroName, std::string value)
{
	m_macros[macroName] = value;
}

ShaderMgr::ShaderMgr()
{

}

} // namespace tzw
