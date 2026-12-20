#include "vtkit/host/validate.hpp"

#include "isobus/isobus/isobus_virtual_terminal_objects.hpp"
#include "isobus/isobus/isobus_virtual_terminal_server_managed_working_set.hpp"

#include <cstdio>
#include <memory>

using isobus::VirtualTerminalObjectType;

namespace vtkit
{
	namespace host
	{
		namespace
		{
			bool has_size(VirtualTerminalObjectType t)
			{
				switch (t)
				{
					case VirtualTerminalObjectType::OutputString:
					case VirtualTerminalObjectType::OutputNumber:
					case VirtualTerminalObjectType::InputNumber:
					case VirtualTerminalObjectType::InputList:
					case VirtualTerminalObjectType::OutputRectangle:
					case VirtualTerminalObjectType::OutputLinearBarGraph:
					case VirtualTerminalObjectType::Container:
					case VirtualTerminalObjectType::Button:
						return true;
					default:
						return false;
				}
			}
		} // namespace

		ValidationResult validate_pool(const std::vector<std::uint8_t> &pool, const Target &target)
		{
			ValidationResult r;
			auto problem = [&](const std::string &text) {
				r.ok = false;
				if (r.problems.size() < 50)
				{
					r.problems.push_back(text);
				}
			};
			if (pool.empty())
			{
				problem("pool is empty");
				return r;
			}
			std::vector<std::uint8_t> copy = pool; // the parser wants a mutable pointer
			auto ws = std::make_shared<isobus::VirtualTerminalServerManagedWorkingSet>();
			std::uint32_t consumed = 0;
			if (!ws->parse_iop_into_objects(copy.data(), static_cast<std::uint32_t>(copy.size()), &consumed) || (consumed != copy.size()))
			{
				problem("parse failed at byte " + std::to_string(consumed));
				return r;
			}
			const auto &tree = ws->get_object_tree();
			const std::uint16_t fonts = (0 != target.fontsSupported) ? target.fontsSupported : kAllFonts;
			char text[160];
			for (const auto &entry : tree)
			{
				const auto &obj = entry.second;
				const auto t = obj->get_object_type();
				if (!obj->get_is_valid(tree))
				{
					problem("object " + std::to_string(obj->get_id()) + " is invalid (missing reference?)");
				}
				if (t == VirtualTerminalObjectType::FontAttributes)
				{
					std::uint32_t size = 0;
					obj->get_attribute(2, size); // font size
					if ((size >= 15) || (0 == (fonts & (1u << size))))
					{
						problem("font " + std::to_string(obj->get_id()) + " uses size " + std::to_string(size) + " the terminal doesn't have");
					}
				}
				if ((target.vtVersion < 4) &&
				    ((t == VirtualTerminalObjectType::OutputString) || (t == VirtualTerminalObjectType::OutputNumber) ||
				     (t == VirtualTerminalObjectType::InputNumber) || (t == VirtualTerminalObjectType::InputString)))
				{
					auto textObj = std::static_pointer_cast<isobus::TextualVTObject>(obj);
					if (textObj->get_vertical_justification() != isobus::TextualVTObject::VerticalJustification::PositionTop)
					{
						problem("object " + std::to_string(obj->get_id()) + " uses vertical justification (VT version 4) in a version 3 pool");
					}
				}
				std::int32_t limitW = 0;
				std::int32_t limitH = 0;
				if ((t == VirtualTerminalObjectType::DataMask) || (t == VirtualTerminalObjectType::AlarmMask))
				{
					limitW = limitH = target.maskPixels;
				}
				else if ((t == VirtualTerminalObjectType::Key) || (t == VirtualTerminalObjectType::WorkingSet))
				{
					limitW = target.softKeyWidth;
					limitH = target.softKeyHeight;
				}
				else if (t == VirtualTerminalObjectType::Button)
				{
					limitW = obj->get_width();
					limitH = obj->get_height();
				}
				else
				{
					continue;
				}
				for (std::uint16_t i = 0; i < obj->get_number_children(); i++)
				{
					auto it = tree.find(obj->get_child_id(i));
					// An object pointer takes the size of what it points at (as built)
					if ((it != tree.end()) && (it->second->get_object_type() == VirtualTerminalObjectType::ObjectPointer))
					{
						it = tree.find(std::static_pointer_cast<isobus::ObjectPointer>(it->second)->get_value());
					}
					if ((it == tree.end()) || !has_size(it->second->get_object_type()))
					{
						continue;
					}
					const auto &child = it->second;
					const std::int32_t x = obj->get_child_x(i);
					const std::int32_t y = obj->get_child_y(i);
					if ((x < 0) || (y < 0) || (x + child->get_width() > limitW) || (y + child->get_height() > limitH))
					{
						std::snprintf(text, sizeof(text), "object %u at (%d,%d) size %ux%u is outside %u (%dx%d)", child->get_id(), x, y,
						              child->get_width(), child->get_height(), obj->get_id(), limitW, limitH);
						problem(text);
					}
				}
			}
			return r;
		}
	} // namespace host
} // namespace vtkit
