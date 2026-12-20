#include "vtkit/host/render_svg.hpp"

#include "vtkit/pool_writer.hpp"

#include "isobus/isobus/isobus_virtual_terminal_objects.hpp"
#include "isobus/isobus/isobus_virtual_terminal_server_managed_working_set.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <sstream>
#include <vector>

using isobus::VirtualTerminalObjectType;

namespace vtkit
{
	namespace host
	{
		namespace
		{
			using Tree = std::map<std::uint16_t, std::shared_ptr<isobus::VTObject>>;

	std::string colour_hex(isobus::VirtualTerminalServerManagedWorkingSet &ws, std::uint8_t index)
			{
				const auto c = ws.get_colour(index);
				char text[8];
				std::snprintf(text, sizeof(text), "#%02X%02X%02X",
				              static_cast<unsigned>(std::lround(c.r * 255.0f)),
				              static_cast<unsigned>(std::lround(c.g * 255.0f)),
				              static_cast<unsigned>(std::lround(c.b * 255.0f)));
				return text;
			}

			std::string escape(const std::string &s)
			{
				std::string out;
				for (char ch : s)
				{
					switch (ch)
					{
						case '<':
							out += "&lt;";
							break;
						case '>':
							out += "&gt;";
							break;
						case '&':
							out += "&amp;";
							break;
						default:
							out += ch;
					}
				}
				return out;
			}

			std::uint32_t attribute(const isobus::VTObject &obj, std::uint8_t aid)
			{
				std::uint32_t v = 0;
				obj.get_attribute(aid, v);
				return v;
			}

			class Renderer
			{
			public:
				Renderer(isobus::VirtualTerminalServerManagedWorkingSet &w, int maskPx, int keyPx) :
				  ws(w), tree(w.get_object_tree()), maskSize(maskPx), keySize(keyPx) {}

				std::string render_mask(std::uint16_t maskId)
				{
					out.str("");
					const auto mask = tree.at(maskId);
					std::uint16_t softKeys = vtkit::kNullId;
					if (mask->get_object_type() == VirtualTerminalObjectType::DataMask)
					{
						softKeys = std::static_pointer_cast<isobus::DataMask>(mask)->get_soft_key_mask();
					}
					else if (mask->get_object_type() == VirtualTerminalObjectType::AlarmMask)
					{
						softKeys = std::static_pointer_cast<isobus::AlarmMask>(mask)->get_soft_key_mask();
					}

					const int size = maskSize;
					const int keyColumn = keySize + 12;
					out << "<svg xmlns='http://www.w3.org/2000/svg' width='" << size + keyColumn << "' height='" << size
					    << "' font-family='DejaVu Sans Mono, monospace'>\n";
					out << "<rect width='" << size + keyColumn << "' height='" << size << "' fill='#202020'/>\n";
					out << "<rect width='" << size << "' height='" << size << "' fill='" << colour_hex(ws, mask->get_background_color()) << "'/>\n";
					children(*mask, 0, 0);

					if (softKeys != vtkit::kNullId)
					{
						const auto skm = tree.at(softKeys);
						for (std::uint16_t i = 0; i < skm->get_number_children(); i++)
						{
							const auto key = tree.at(skm->get_child_id(i));
							const int x = size + 6;
							const int y = 6 + i * (keySize + 8);
							out << "<rect x='" << x << "' y='" << y << "' width='" << keySize << "' height='" << keySize
							    << "' rx='4' fill='" << colour_hex(ws, key->get_background_color()) << "'/>\n";
							children(*key, x, y);
						}
					}
					out << "</svg>\n";
					return out.str();
				}

			private:
				isobus::VirtualTerminalServerManagedWorkingSet &ws;
				const Tree &tree;
				int maskSize;
				int keySize;
				std::ostringstream out;

				void children(const isobus::VTObject &parent, int ox, int oy)
				{
					for (std::uint16_t i = 0; i < parent.get_number_children(); i++)
					{
						draw(parent.get_child_id(i), ox + parent.get_child_x(i), oy + parent.get_child_y(i));
					}
				}

				void text(const std::string &value, int x, int y, int w, int h, std::uint16_t fontId, int hjust, int vjust, bool wrap)
				{
					const auto font = std::static_pointer_cast<isobus::FontAttributes>(tree.at(fontId));
					const int cw = font->get_font_width_pixels();
					const int ch = font->get_font_height_pixels();
					std::vector<std::string> lines;
					std::string trimmed = value;
					while (!trimmed.empty() && trimmed.back() == ' ')
					{
						trimmed.pop_back();
					}
					if (wrap && cw > 0)
					{
						const std::size_t perLine = static_cast<std::size_t>(std::max(1, w / cw));
						std::istringstream words(trimmed);
						std::string word, line;
						while (words >> word)
						{
							if (!line.empty() && line.size() + 1 + word.size() > perLine)
							{
								lines.push_back(line);
								line.clear();
							}
							line += (line.empty() ? "" : " ") + word;
						}
						if (!line.empty())
						{
							lines.push_back(line);
						}
					}
					else
					{
						lines.push_back(trimmed);
					}
					const int total = static_cast<int>(lines.size()) * ch;
					int top = y;
					if (vjust == 1)
					{
						top = y + (h - total) / 2;
					}
					else if (vjust == 2)
					{
						top = y + h - total;
					}
					const char *anchor = (hjust == 1) ? "middle" : (hjust == 2) ? "end" : "start";
					const int tx = (hjust == 1) ? x + w / 2 : (hjust == 2) ? x + w : x;
					for (std::size_t l = 0; l < lines.size(); l++)
					{
						out << "<text x='" << tx << "' y='" << top + static_cast<int>(l) * ch + ch * 4 / 5 << "' font-size='" << ch
						    << "' textLength='" << std::min<int>(static_cast<int>(lines[l].size()) * cw, w) << "' lengthAdjust='spacingAndGlyphs' text-anchor='" << anchor
						    << "' fill='" << colour_hex(ws, font->get_colour()) << "'>" << escape(lines[l]) << "</text>\n";
					}
				}

				std::string number_text(std::uint32_t raw, float scale, std::uint8_t decimals)
				{
					char buf[32];
					std::snprintf(buf, sizeof(buf), "%.*f", decimals, static_cast<double>(raw) * static_cast<double>(scale));
					return buf;
				}

				std::uint32_t number_value(const isobus::NumberVTObject &n)
				{
					const std::uint16_t var = n.get_variable_reference();
					if (var != vtkit::kNullId)
					{
						return std::static_pointer_cast<isobus::NumberVariable>(tree.at(var))->get_value();
					}
					return n.get_value();
				}

				void draw(std::uint16_t objectId, int x, int y)
				{
					const auto obj = tree.at(objectId);
					const int w = obj->get_width();
					const int h = obj->get_height();
					switch (obj->get_object_type())
					{
						case VirtualTerminalObjectType::OutputRectangle:
						{
							auto rect = std::static_pointer_cast<isobus::OutputRectangle>(obj);
							std::string fill = "none";
							if (rect->get_fill_attributes() != vtkit::kNullId)
							{
								const auto fa = tree.at(rect->get_fill_attributes());
								fill = colour_hex(ws, static_cast<std::uint8_t>(attribute(*fa, 2)));
							}
							out << "<rect x='" << x << "' y='" << y << "' width='" << w << "' height='" << h << "' fill='" << fill << "'/>\n";
						}
						break;

						case VirtualTerminalObjectType::OutputString:
						{
							auto s = std::static_pointer_cast<isobus::OutputString>(obj);
							std::string value = s->get_value();
							if (s->get_variable_reference() != vtkit::kNullId)
							{
								value = std::static_pointer_cast<isobus::StringVariable>(tree.at(s->get_variable_reference()))->get_value();
							}
							if (!s->get_option(isobus::OutputString::Options::Transparent))
							{
								out << "<rect x='" << x << "' y='" << y << "' width='" << w << "' height='" << h << "' fill='" << colour_hex(ws, s->get_background_color()) << "'/>\n";
							}
							text(value, x, y, w, h, s->get_font_attributes(), static_cast<int>(s->get_horizontal_justification()), static_cast<int>(s->get_vertical_justification()), s->get_option(isobus::OutputString::Options::AutoWrap));
						}
						break;

						case VirtualTerminalObjectType::OutputNumber:
						{
							auto n = std::static_pointer_cast<isobus::OutputNumber>(obj);
							text(number_text(number_value(*n), n->get_scale(), n->get_number_of_decimals()), x, y, w, h, n->get_font_attributes(), static_cast<int>(n->get_horizontal_justification()), static_cast<int>(n->get_vertical_justification()), false);
						}
						break;

						case VirtualTerminalObjectType::InputNumber:
						{
							auto n = std::static_pointer_cast<isobus::InputNumber>(obj);
							out << "<rect x='" << x << "' y='" << y << "' width='" << w << "' height='" << h << "' fill='" << colour_hex(ws, n->get_background_color()) << "' stroke='#808080'/>\n";
							text(number_text(number_value(*n), n->get_scale(), n->get_number_of_decimals()), x - 4, y, w, h, n->get_font_attributes(), static_cast<int>(n->get_horizontal_justification()), static_cast<int>(n->get_vertical_justification()), false);
						}
						break;

						case VirtualTerminalObjectType::InputList:
						{
							auto l = std::static_pointer_cast<isobus::InputList>(obj);
							out << "<rect x='" << x << "' y='" << y << "' width='" << w << "' height='" << h << "' fill='#FFFFFF' stroke='#808080'/>\n";
							std::uint32_t index = l->get_value();
							if (l->get_variable_reference() != vtkit::kNullId)
							{
								index = std::static_pointer_cast<isobus::NumberVariable>(tree.at(l->get_variable_reference()))->get_value();
							}
							if (index < l->get_number_children())
							{
								draw(l->get_child_id(static_cast<std::uint16_t>(index)), x, y);
							}
						}
						break;

						case VirtualTerminalObjectType::OutputLinearBarGraph:
						{
							auto b = std::static_pointer_cast<isobus::OutputLinearBarGraph>(obj);
							std::uint32_t value = b->get_value();
							if (b->get_variable_reference() != vtkit::kNullId)
							{
								value = std::static_pointer_cast<isobus::NumberVariable>(tree.at(b->get_variable_reference()))->get_value();
							}
							const float span = static_cast<float>(b->get_max_value() - b->get_min_value());
							const float frac = std::min(1.0f, std::max(0.0f, (static_cast<float>(value) - b->get_min_value()) / span));
							const float target = (static_cast<float>(b->get_target_value()) - b->get_min_value()) / span;
							const bool horizontal = b->get_option(isobus::OutputLinearBarGraph::Options::AxisOrientation);
							const std::string colour = colour_hex(ws, b->get_colour());
							out << "<rect x='" << x << "' y='" << y << "' width='" << w << "' height='" << h << "' fill='none' stroke='" << colour << "'/>\n";
							if (horizontal)
							{
								out << "<rect x='" << x << "' y='" << y << "' width='" << w * frac << "' height='" << h << "' fill='" << colour << "'/>\n";
								out << "<line x1='" << x + w * target << "' x2='" << x + w * target << "' y1='" << y - 2 << "' y2='" << y + h + 2 << "' stroke='" << colour_hex(ws, b->get_target_line_colour()) << "' stroke-width='2'/>\n";
							}
							else
							{
								out << "<rect x='" << x << "' y='" << y + h * (1.0f - frac) << "' width='" << w << "' height='" << h * frac << "' fill='" << colour << "'/>\n";
								out << "<line x1='" << x - 2 << "' x2='" << x + w + 2 << "' y1='" << y + h * (1.0f - target) << "' y2='" << y + h * (1.0f - target) << "' stroke='" << colour_hex(ws, b->get_target_line_colour()) << "' stroke-width='2'/>\n";
							}
						}
						break;

						case VirtualTerminalObjectType::Container:
							children(*obj, x, y);
							break;

						case VirtualTerminalObjectType::Button:
						{
							auto button = std::static_pointer_cast<isobus::Button>(obj);
							out << "<rect x='" << x << "' y='" << y << "' width='" << w << "' height='" << h << "' fill='" << colour_hex(ws, button->get_background_color())
							    << "' stroke='" << colour_hex(ws, button->get_border_colour()) << "' stroke-width='2'/>\n";
							children(*obj, x, y);
						}
						break;

						case VirtualTerminalObjectType::ObjectPointer:
						{
							const std::uint16_t target = std::static_pointer_cast<isobus::ObjectPointer>(obj)->get_value();
							if ((target != vtkit::kNullId) && (tree.count(target) != 0))
							{
								draw(target, x, y);
							}
						}
						break;

						default:
							break;
					}
				}
			};
		} // namespace

		std::string render_mask_svg(isobus::VirtualTerminalServerManagedWorkingSet &ws, std::uint16_t maskId, std::uint16_t maskPixels,
		                            std::uint16_t softKeyPixels)
		{
			Renderer renderer(ws, maskPixels, softKeyPixels);
			return renderer.render_mask(maskId);
		}
	} // namespace host
} // namespace vtkit
