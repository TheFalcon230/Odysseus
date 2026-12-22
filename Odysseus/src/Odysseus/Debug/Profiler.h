#pragma once

#include <vector>
#include <string>
#include <mutex>

namespace Odysseus
{
    struct ProfileGraphResult
    {
        const char* Name;
        float ExecutionTime;

        ProfileGraphResult(const char* name, float time)
            :ExecutionTime(time), Name(name)
        {

        }
    };

    class Profiler
    {
    public:
        static Profiler& Get()
        {
            static Profiler instance;
            return instance;
        }

        void AddResult(const ProfileGraphResult& result)
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_ProfileResults.push_back(result);
        }

        std::vector<ProfileGraphResult> GetResults()
        {
            std::lock_guard<std::mutex> lock(m_Mutex);

            auto results = std::move(m_ProfileResults);
            m_ProfileResults.clear();

            return results;
        }

    private:
        std::vector<ProfileGraphResult> m_ProfileResults;
        std::mutex m_Mutex;
    };
}