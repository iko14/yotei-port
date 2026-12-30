#include "graphics/host_gpu/renderer/upscaler/fsrModels.h"

#include "common/common.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <fmt/format.h>
#include <span>
#include <vector>

#if KYTY_PLATFORM == KYTY_PLATFORM_WINDOWS
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace Libs::Graphics::FsrModels {
namespace {

struct Entry {
	Model            model;
	const char*      name;
	std::string_view type; // Name of the class in the library's type information.
};

constexpr std::array ENTRIES {
    Entry {Model::Fp8, "fp8", ".?AVffxProvider_FSR4@@"},
    Entry {Model::Int8, "int8", ".?AVffxProvider_FSR4_Int8@@"},
    Entry {Model::Int8Navi2, "int8-rdna2", ".?AVffxProvider_FSR4_Int8_Navi2@@"},
    Entry {Model::Int8Lite, "int8-lite", ".?AVffxProvider_FSR4Lite_Int8@@"},
};

} // namespace

std::optional<Model> Parse(std::string_view name) {
	const auto found =
	    std::ranges::find_if(ENTRIES, [&](const Entry& entry) { return name == entry.name; });
	return found != ENTRIES.end() ? std::optional(found->model) : std::nullopt;
}

const char* Name(Model model) {
	return std::ranges::find(ENTRIES, model, &Entry::model)->name;
}

#if KYTY_PLATFORM == KYTY_PLATFORM_WINDOWS

namespace {

// bool IsSupported(void* device), the third virtual function of a provider.
using IsSupported                   = bool (*)(void* provider, void* device);
constexpr size_t IS_SUPPORTED_INDEX = 2;

struct Hook {
	void**       table;
	const Entry* entry;
	IsSupported  own;
	bool         asked, own_answer, answer;
};

std::vector<Hook>    g_hooks; // Complete before the library calls into it.
std::optional<Model> g_selected;

bool Answer(void* provider, void* device) {
	void** const table = *static_cast<void***>(provider);
	for (auto& hook: g_hooks) {
		if (hook.table == table) {
			hook.own_answer = hook.own(provider, device);
			hook.asked      = true;
			// FP8 needs a device extension, so there the library's answer counts.
			hook.answer = hook.entry->model == g_selected &&
			              (hook.own_answer || hook.entry->model != Model::Fp8);
			return hook.answer;
		}
	}
	return false;
}

// The virtual function table of a class, by MSVC's type information on 64-bit: the table follows a
// pointer to an object locator, which holds the offsets of the type descriptor and of itself.
void** FindTable(HMODULE module, std::string_view type) {
	const auto* base    = reinterpret_cast<const uint8_t*>(module);
	const auto* headers = reinterpret_cast<const IMAGE_NT_HEADERS64*>(
	    base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
	const std::span sections(IMAGE_FIRST_SECTION(headers), headers->FileHeader.NumberOfSections);
	const auto      each = [&](size_t step, auto&& takes) -> const uint8_t* {
        for (const auto& section: sections) {
            if ((section.Characteristics & IMAGE_SCN_MEM_READ) == 0 ||
                (section.Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0) {
                continue;
            }
            const auto* data = base + section.VirtualAddress;
            for (size_t i = 0; i + 64 <= section.Misc.VirtualSize; i += step) {
                if (takes(data + i)) return data + i;
            }
        }
        return nullptr;
	};
	const auto* name = each(8, [&](const uint8_t* at) {
		return type.size() < 64 && std::memcmp(at, type.data(), type.size()) == 0 &&
		       at[type.size()] == 0;
	});
	if (name == nullptr) {
		return nullptr;
	}
	const auto  descriptor = static_cast<uint32_t>(name - 16 - base);
	const auto* locator    = each(4, [&](const uint8_t* at) {
        uint32_t words[6];
        std::memcpy(words, at, sizeof(words));
        return words[0] == 1 && words[1] == 0 && words[3] == descriptor &&
               words[5] == static_cast<uint32_t>(at - base);
    });
	if (locator == nullptr) {
		return nullptr;
	}
	const auto* pointer = each(8, [&](const uint8_t* at) {
		return *reinterpret_cast<const uint8_t* const*>(at) == locator;
	});
	return pointer != nullptr ? reinterpret_cast<void**>(const_cast<uint8_t*>(pointer) + 8)
	                          : nullptr;
}

} // namespace

bool Select(Model model) {
	g_selected = model;
	bool has   = false;
	// The driver may bring a newer library than the one in the folder.
	for (const auto* library: {L"amd_fidelityfx_upscaler_vk.dll", L"amdvkffx64.dll"}) {
		const auto module = GetModuleHandleW(library);
		if (module == nullptr) {
			continue;
		}
		std::vector<Hook> hooks;
		for (const auto& entry: ENTRIES) {
			if (void** table = FindTable(module, entry.type); table != nullptr) {
				hooks.push_back({table, &entry,
				                 reinterpret_cast<IsSupported>(table[IS_SUPPORTED_INDEX]), false,
				                 false, false});
			}
		}
		// Libraries with one model have other tables.
		if (hooks.size() < 2 || std::ranges::none_of(hooks, [&](const Hook& hook) {
			    return hook.entry->model == model;
		    })) {
			continue;
		}
		for (const auto& hook: hooks) {
			g_hooks.push_back(hook);
		}
		has = true;
	}
	for (const auto& hook: g_hooks) {
		void** entry      = hook.table + IS_SUPPORTED_INDEX;
		DWORD  protection = 0;
		if (*entry == reinterpret_cast<void*>(&Answer) ||
		    VirtualProtect(entry, sizeof(*entry), PAGE_READWRITE, &protection) == 0) {
			continue;
		}
		*entry = reinterpret_cast<void*>(&Answer);
		VirtualProtect(entry, sizeof(*entry), protection, &protection);
	}
	return has;
}

std::string Answers() {
	std::string text;
	for (const auto& hook: g_hooks) {
		text += fmt::format("{}{}: {}", text.empty() ? "" : ", ", hook.entry->name,
		                    !hook.asked ? "not asked"
		                    : hook.answer
		                        ? (hook.own_answer ? "used" : "used, though the library would not")
		                    : hook.own_answer ? "supported"
		                                      : "not supported");
	}
	return text;
}

#else

bool Select(Model) {
	return false;
}

std::string Answers() {
	return {};
}

#endif

} // namespace Libs::Graphics::FsrModels
