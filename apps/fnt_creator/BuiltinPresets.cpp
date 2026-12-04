#include "BuiltinPresets.h"

#include <iterator>

namespace editor_presets
{
    namespace
    {
        constexpr BuiltinPreset k_3d{
            "3d", "3D 效果", "3D Effect",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 50,
                    "color": "#FFFFFFFF",
                    "shadows": [
                        {
                            "offsetx": 1,
                            "offsety": 1,
                            "blur_radius": 0,
                            "color": "#000000ff"
                        },
                        {
                            "offsetx": 2,
                            "offsety": 2,
                            "blur_radius": 0,
                            "color": "#111111ff"
                        },
                        {
                            "offsetx": 3,
                            "offsety": 3,
                            "blur_radius": 0,
                            "color": "#222222ff"
                        },
                        {
                            "offsetx": 4,
                            "offsety": 4,
                            "blur_radius": 0,
                            "color": "#333333ff"
                        },
                        {
                            "offsetx": 5,
                            "offsety": 5,
                            "blur_radius": 0,
                            "color": "#444444ff"
                        },
                        {
                            "offsetx": 6,
                            "offsety": 6,
                            "blur_radius": 0,
                            "color": "#555555ff"
                        },
                        {
                            "offsetx": 7,
                            "offsety": 7,
                            "blur_radius": 0,
                            "color": "#666666ff"
                        },
                        {
                            "offsetx": 8,
                            "offsety": 8,
                            "blur_radius": 0,
                            "color": "#777777ff"
                        },
                        {
                            "offsetx": 9,
                            "offsety": 9,
                            "blur_radius": 0,
                            "color": "#888888ff"
                        }
                    ],
                    "effect": {
                        "effect_type": "none",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#E30AFFFF",
                                "#DBFFE6FF",
                                "#0000FFFF"
                            ],
                            "pos": [
                                0,
                                0.8,
                                1
                            ]
                        }
                    },
                    "background_color": "",
                    "is_bold": true,
                    "is_italic": false,
                    "outline_thickness": 0,
                    "outline_thickness_render_scale": 1,
                    "outline_color": "#ffffffff",
                    "outline_effect": {
                        "effect_type": "none",
                        "linear_gradient": {
                            "begin": {
                                "x": 0,
                                "y": 0
                            },
                            "end": {
                                "x": 1,
                                "y": 1
                            },
                            "colors": [
                                "#8F1FFFFF",
                                "#FF00FFFF"
                            ],
                            "pos": [
                                0,
                                1
                            ]
                        }
                    }
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_silver_frost{
            "silver_frost", "冷光秘银", "Silver Frost",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 52,
                    "color": "#FFFFFFFF",
                    "blend_mode": "SrcOver",
                    "background_color": "#00000000",
                    "is_bold": true,
                    "is_italic": false,
                    "outline_thickness": 2,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#263848FF",
                    "outline_blend_mode": "SrcOver",
                    "effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#FFFFFFFF",
                                "#C6D8E8FF",
                                "#5F7896FF",
                                "#F4FBFFFF",
                                "#94B4CEFF"
                            ],
                            "pos": [
                                0,
                                0.35,
                                0.48,
                                0.53,
                                1
                            ]
                        }
                    },
                    "outline_effect": {
                        "effect_type": "none"
                    },
                    "shadows": [
                        {
                            "offsetx": 0,
                            "offsety": 2,
                            "blur_radius": 2,
                            "color": "#0A193DB0",
                            "blend_mode": "SrcOver"
                        }
                    ],
                    "outline_shadows": []
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_retro_pixel{
            "retro_pixel", "复古像素", "Retro Pixel",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 48,
                    "color": "#DDF5B3FF",
                    "blend_mode": "SrcOver",
                    "background_color": "#00000000",
                    "is_bold": true,
                    "is_italic": false,
                    "outline_thickness": 2,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#273D32FF",
                    "outline_blend_mode": "SrcOver",
                    "effect": {
                        "effect_type": "none"
                    },
                    "outline_effect": {
                        "effect_type": "none"
                    },
                    "shadows": [
                        {
                            "offsetx": 3,
                            "offsety": 3,
                            "blur_radius": 0,
                            "color": "#273D32FF",
                            "blend_mode": "SrcOver"
                        }
                    ],
                    "outline_shadows": [
                        {
                            "offsetx": 3,
                            "offsety": 3,
                            "blur_radius": 0,
                            "color": "#14231FFF",
                            "blend_mode": "SrcOver"
                        }
                    ]
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_outer_glow{
            "outer_glow", "外发光", "Outer Glow",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 60,
                    "color": "#FFFFFFFF",
                    "shadows": [
                        {
                            "offsetx": 5,
                            "offsety": 5,
                            "blur_radius": 10,
                            "color": "#0000ffff"
                        },
                        {
                            "offsetx": -10,
                            "offsety": 5,
                            "blur_radius": 10,
                            "color": "#00ff00ff"
                        }
                    ],
                    "background_color": "",
                    "is_bold": true,
                    "is_italic": false,
                    "outline_thickness": 3,
                    "outline_thickness_render_scale": 1,
                    "outline_color": "#000000ff"
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_layered_glow{
            "layered_glow", "多层外发光", "Layered Glow",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 40,
                    "color": "#DDDDDDFF",
                    "shadows": [
                        {
                            "offsetx": 0,
                            "offsety": 0,
                            "blur_radius": 4,
                            "color": "#00ffffff"
                        },
                        {
                            "offsetx": 0,
                            "offsety": 0,
                            "blur_radius": 8,
                            "color": "#00ffffff"
                        },
                        {
                            "offsetx": 0,
                            "offsety": 0,
                            "blur_radius": 16,
                            "color": "#ff00ffff"
                        }
                    ],
                    "effect": {
                        "effect_type": "none",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#E30AFFFF",
                                "#DBFFE6FF",
                                "#0000FFFF"
                            ],
                            "pos": [
                                0,
                                0.8,
                                1
                            ]
                        }
                    },
                    "background_color": "",
                    "is_bold": false,
                    "is_italic": false,
                    "outline_thickness": 0,
                    "outline_thickness_render_scale": 1,
                    "outline_color": "#ffffffff",
                    "outline_effect": {
                        "effect_type": "none",
                        "linear_gradient": {
                            "begin": {
                                "x": 0,
                                "y": 0
                            },
                            "end": {
                                "x": 1,
                                "y": 1
                            },
                            "colors": [
                                "#8F1FFFFF",
                                "#FF00FFFF"
                            ],
                            "pos": [
                                0,
                                1
                            ]
                        }
                    }
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_multi_stop_gradient{
            "multi_stop_gradient", "多级颜色渐变", "Multi-stop Gradient",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 40,
                    "color": "#ffffffff",
                    "effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#E30AFFFF",
                                "#DBFFE6FF",
                                "#0000FFFF"
                            ],
                            "pos": [
                                0,
                                0.8,
                                1
                            ]
                        }
                    },
                    "background_color": "",
                    "is_bold": false,
                    "is_italic": false,
                    "outline_thickness": 3,
                    "outline_color": "#0c0c0cff",
                    "outline_effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0,
                                "y": 0
                            },
                            "end": {
                                "x": 1,
                                "y": 1
                            },
                            "colors": [
                                "#00FFFFFF",
                                "#FF00FFFF",
                                "#FFFF00FF",
                                "#0000FFFF",
                                "#00FF00FF",
                                "#FF0000FF"
                            ],
                            "pos": [
                                0,
                                0.1,
                                0.2,
                                0.5,
                                0.6,
                                1
                            ]
                        }
                    }
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_hollow_text{
            "hollow_text", "文字镂空", "Hollow Text",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 40,
                    "color": "#00000000",
                    "blend_mode": "Clear",
                    "effect": {
                        "effect_type": "none",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#FFFFFFFF",
                                "#FFBDE9FF"
                            ],
                            "pos": [
                                0,
                                1
                            ]
                        }
                    },
                    "background_color": "",
                    "is_bold": false,
                    "is_italic": false,
                    "outline_thickness": 3,
                    "outline_color": "#0c0c0cff",
                    "outline_effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#8F1FFFFF",
                                "#FF00FFFF"
                            ],
                            "pos": [
                                0,
                                1
                            ]
                        }
                    }
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_hollow_outline{
            "hollow_outline", "文字镂空描边", "Hollow Outline",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 61,
                    "color": "#ffffffff",
                    "blend_mode": "Clear",
                    "shadows": [],
                    "effect": {
                        "effect_type": "none",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 1
                            },
                            "end": {
                                "x": 0.5,
                                "y": 0
                            },
                            "colors": [],
                            "pos": []
                        }
                    },
                    "background_color": "#e86f6f00",
                    "is_bold": 0,
                    "is_italic": 0,
                    "outline_thickness": 4,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#ffffffff",
                    "outline_blend_mode": "",
                    "outline_effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.403,
                                "y": 1
                            },
                            "end": {
                                "x": 0.5,
                                "y": 0
                            },
                            "colors": [
                                "#314f72ff",
                                "#d04040ff"
                            ],
                            "pos": []
                        }
                    },
                    "outline_shadows": []
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_sunset_orange{
            "sunset_orange", "日落橙霞", "Sunset Orange",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 48,
                    "color": "#FFFFFFFF",
                    "blend_mode": "SrcOver",
                    "background_color": "#00000000",
                    "is_bold": true,
                    "is_italic": false,
                    "outline_thickness": 2,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#612961FF",
                    "outline_blend_mode": "SrcOver",
                    "effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#FFF0B7FF",
                                "#FFB26BFF",
                                "#EC6C85FF",
                                "#A45CB2FF"
                            ],
                            "pos": [
                                0,
                                0.33,
                                0.67,
                                1
                            ]
                        }
                    },
                    "outline_effect": {
                        "effect_type": "none"
                    },
                    "shadows": [],
                    "outline_shadows": [
                        {
                            "offsetx": 1,
                            "offsety": 3,
                            "blur_radius": 2,
                            "color": "#49274588",
                            "blend_mode": "SrcOver"
                        }
                    ]
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_simple_outline{
            "simple_outline", "普通描边", "Simple Outline",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 40,
                    "color": "#FFFFFFFF",
                    "background_color": "",
                    "is_bold": true,
                    "is_italic": false,
                    "outline_thickness": 3,
                    "outline_thickness_render_scale": 1,
                    "outline_color": "#000000ff"
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_minimal_white{
            "minimal_white", "极简白字", "Minimal White",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 40,
                    "color": "#FFFFFFFF",
                    "blend_mode": "SrcOver",
                    "background_color": "#00000000",
                    "is_bold": false,
                    "is_italic": false,
                    "outline_thickness": 0,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#000000FF",
                    "outline_blend_mode": "SrcOver",
                    "effect": {
                        "effect_type": "none"
                    },
                    "outline_effect": {
                        "effect_type": "none"
                    },
                    "shadows": [
                        {
                            "offsetx": 0,
                            "offsety": 1,
                            "blur_radius": 1,
                            "color": "#00000088",
                            "blend_mode": "SrcOver"
                        }
                    ],
                    "outline_shadows": []
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_soft_cream{
            "soft_cream", "柔和奶油", "Soft Cream",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 44,
                    "color": "#FFFFFFFF",
                    "blend_mode": "SrcOver",
                    "background_color": "#00000000",
                    "is_bold": false,
                    "is_italic": false,
                    "outline_thickness": 1,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#C5A18FFF",
                    "outline_blend_mode": "SrcOver",
                    "effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#FFFDF4FF",
                                "#F3D8B9FF"
                            ],
                            "pos": [
                                0.0,
                                1.0
                            ]
                        }
                    },
                    "outline_effect": {
                        "effect_type": "none"
                    },
                    "shadows": [],
                    "outline_shadows": [
                        {
                            "offsetx": 1,
                            "offsety": 2,
                            "blur_radius": 2,
                            "color": "#553E3C66",
                            "blend_mode": "SrcOver"
                        }
                    ]
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_dreamy_amethyst{
            "dreamy_amethyst", "梦幻紫晶", "Dreamy Amethyst",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 50,
                    "color": "#FFFFFFFF",
                    "blend_mode": "SrcOver",
                    "background_color": "#00000000",
                    "is_bold": true,
                    "is_italic": false,
                    "outline_thickness": 2,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#422871FF",
                    "outline_blend_mode": "SrcOver",
                    "effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#FFF0FFFF",
                                "#CF9CF5FF",
                                "#7F50BDFF",
                                "#C792ECFF"
                            ],
                            "pos": [
                                0,
                                0.4,
                                0.55,
                                1
                            ]
                        }
                    },
                    "outline_effect": {
                        "effect_type": "none"
                    },
                    "shadows": [],
                    "outline_shadows": [
                        {
                            "offsetx": 0,
                            "offsety": 0,
                            "blur_radius": 4,
                            "color": "#BC72ED88",
                            "blend_mode": "SrcOver"
                        }
                    ]
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_sea_salt_blue{
            "sea_salt_blue", "海盐蓝调", "Sea Salt Blue",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 44,
                    "color": "#FFFFFFFF",
                    "blend_mode": "SrcOver",
                    "background_color": "#00000000",
                    "is_bold": true,
                    "is_italic": false,
                    "outline_thickness": 2,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#274F80FF",
                    "outline_blend_mode": "SrcOver",
                    "effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#F5FCFFFF",
                                "#A4D5FBFF",
                                "#689BD7FF"
                            ],
                            "pos": [
                                0.0,
                                0.5,
                                1.0
                            ]
                        }
                    },
                    "outline_effect": {
                        "effect_type": "none"
                    },
                    "shadows": [],
                    "outline_shadows": [
                        {
                            "offsetx": 2,
                            "offsety": 3,
                            "blur_radius": 1,
                            "color": "#143A6266",
                            "blend_mode": "SrcOver"
                        }
                    ]
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_gradient_outline{
            "gradient_outline", "渐变描边", "Gradient Outline",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 100,
                    "color": "#230429ff",
                    "blend_mode": "Default",
                    "shadows": [],
                    "effect": {
                        "effect_type": "none",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 1
                            },
                            "end": {
                                "x": 0.5,
                                "y": 0
                            },
                            "colors": [],
                            "pos": []
                        }
                    },
                    "background_color": "#e86f6f00",
                    "is_bold": 0,
                    "is_italic": 0,
                    "outline_thickness": 6,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#ffffffff",
                    "outline_blend_mode": "",
                    "outline_effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.403,
                                "y": 1
                            },
                            "end": {
                                "x": 0.5,
                                "y": 0
                            },
                            "colors": [
                                "#314f72ff",
                                "#d04040ff"
                            ],
                            "pos": []
                        }
                    },
                    "outline_shadows": []
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_comic_burst{
            "comic_burst", "漫画爆炸", "Comic Burst",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 56,
                    "color": "#FFFFFFFF",
                    "blend_mode": "SrcOver",
                    "background_color": "#00000000",
                    "is_bold": true,
                    "is_italic": true,
                    "outline_thickness": 3,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#241F31FF",
                    "outline_blend_mode": "SrcOver",
                    "effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#FFF47CFF",
                                "#FFC536FF",
                                "#FF922EFF"
                            ],
                            "pos": [
                                0.0,
                                0.5,
                                1.0
                            ]
                        }
                    },
                    "outline_effect": {
                        "effect_type": "none"
                    },
                    "shadows": [],
                    "outline_shadows": [
                        {
                            "offsetx": 4,
                            "offsety": 4,
                            "blur_radius": 0,
                            "color": "#241F31FF",
                            "blend_mode": "SrcOver"
                        }
                    ]
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_lava_flame{
            "lava_flame", "熔岩火焰", "Lava Flame",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 56,
                    "color": "#FFFFFFFF",
                    "blend_mode": "SrcOver",
                    "background_color": "#00000000",
                    "is_bold": true,
                    "is_italic": false,
                    "outline_thickness": 2,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#7B210AFF",
                    "outline_blend_mode": "SrcOver",
                    "effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#FFFFD5FF",
                                "#FFE068FF",
                                "#FF8A28FF",
                                "#E42A16FF"
                            ],
                            "pos": [
                                0.0,
                                0.3333,
                                0.6667,
                                1.0
                            ]
                        }
                    },
                    "outline_effect": {
                        "effect_type": "none"
                    },
                    "shadows": [],
                    "outline_shadows": [
                        {
                            "offsetx": 0,
                            "offsety": -2,
                            "blur_radius": 5,
                            "color": "#FF6B2399",
                            "blend_mode": "SrcOver"
                        },
                        {
                            "offsetx": 1,
                            "offsety": 3,
                            "blur_radius": 1,
                            "color": "#351016CC",
                            "blend_mode": "SrcOver"
                        }
                    ]
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_royal_gold{
            "royal_gold", "王者鎏金", "Royal Gold",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 56,
                    "color": "#FFFFFFFF",
                    "blend_mode": "SrcOver",
                    "background_color": "#00000000",
                    "is_bold": true,
                    "is_italic": false,
                    "outline_thickness": 2,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#623519FF",
                    "outline_blend_mode": "SrcOver",
                    "effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#FFFFD6FF",
                                "#F7D16AFF",
                                "#A65A15FF",
                                "#FFF1A3FF",
                                "#E8A637FF",
                                "#8E4A12FF"
                            ],
                            "pos": [
                                0,
                                0.3,
                                0.49,
                                0.52,
                                0.8,
                                1
                            ]
                        }
                    },
                    "outline_effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#9A651EFF",
                                "#3D210FFF"
                            ],
                            "pos": [
                                0.0,
                                1.0
                            ]
                        }
                    },
                    "shadows": [],
                    "outline_shadows": [
                        {
                            "offsetx": 2,
                            "offsety": 3,
                            "blur_radius": 1,
                            "color": "#201009D0",
                            "blend_mode": "SrcOver"
                        }
                    ]
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_paper_silhouette{
            "paper_silhouette", "纸张剪影", "Paper Silhouette",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 48,
                    "color": "#FFF5DCFF",
                    "blend_mode": "SrcOver",
                    "background_color": "#00000000",
                    "is_bold": true,
                    "is_italic": false,
                    "outline_thickness": 1,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#F2D8B6FF",
                    "outline_blend_mode": "SrcOver",
                    "effect": {
                        "effect_type": "none"
                    },
                    "outline_effect": {
                        "effect_type": "none"
                    },
                    "shadows": [],
                    "outline_shadows": [
                        {
                            "offsetx": 5,
                            "offsety": 5,
                            "blur_radius": 0,
                            "color": "#4B353780",
                            "blend_mode": "SrcOver"
                        },
                        {
                            "offsetx": 2,
                            "offsety": 2,
                            "blur_radius": 0,
                            "color": "#D3A67EFF",
                            "blend_mode": "SrcOver"
                        }
                    ]
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_emerald_gem{
            "emerald_gem", "翡翠宝石", "Emerald Gem",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 52,
                    "color": "#FFFFFFFF",
                    "blend_mode": "SrcOver",
                    "background_color": "#00000000",
                    "is_bold": true,
                    "is_italic": false,
                    "outline_thickness": 2,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#15533AFF",
                    "outline_blend_mode": "SrcOver",
                    "effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#E3FFEFFF",
                                "#59E9ABFF",
                                "#11845DFF",
                                "#9FF4BFFF",
                                "#1B9B71FF"
                            ],
                            "pos": [
                                0,
                                0.28,
                                0.48,
                                0.54,
                                1
                            ]
                        }
                    },
                    "outline_effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#7EF0A9FF",
                                "#0D463BFF"
                            ],
                            "pos": [
                                0.0,
                                1.0
                            ]
                        }
                    },
                    "shadows": [],
                    "outline_shadows": [
                        {
                            "offsetx": 1,
                            "offsety": 3,
                            "blur_radius": 1,
                            "color": "#082F2EC0",
                            "blend_mode": "SrcOver"
                        }
                    ]
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_english_display{
            "english_display", "英文艺术字", "English Display",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 40,
                    "color": "#FFFFFFFF",
                    "background_color": "",
                    "is_italic": false,
                    "outline_thickness": 5,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#ffffffff",
                    "outline_effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0,
                                "y": 1
                            },
                            "end": {
                                "x": 1,
                                "y": 1
                            },
                            "colors": [
                                "#741DE7FF",
                                "#E44D1FFF",
                                "#F21A14FF"
                            ],
                            "pos": []
                        }
                    },
                    "outline_shadows": []
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_strawberry_candy{
            "strawberry_candy", "草莓软糖", "Strawberry Candy",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 48,
                    "color": "#FFFFFFFF",
                    "blend_mode": "SrcOver",
                    "background_color": "#00000000",
                    "is_bold": true,
                    "is_italic": false,
                    "outline_thickness": 3,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#FFFFFFFF",
                    "outline_blend_mode": "SrcOver",
                    "effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#FFF3F8FF",
                                "#FF9BC8FF",
                                "#EC4C92FF"
                            ],
                            "pos": [
                                0.0,
                                0.5,
                                1.0
                            ]
                        }
                    },
                    "outline_effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#FFFFFFFF",
                                "#FFD5E9FF"
                            ],
                            "pos": [
                                0.0,
                                1.0
                            ]
                        }
                    },
                    "shadows": [],
                    "outline_shadows": [
                        {
                            "offsetx": 1,
                            "offsety": 4,
                            "blur_radius": 1,
                            "color": "#A62E6CB0",
                            "blend_mode": "SrcOver"
                        }
                    ]
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_mint_crystal{
            "mint_crystal", "薄荷冰晶", "Mint Crystal",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 52,
                    "color": "#FFFFFFFF",
                    "blend_mode": "SrcOver",
                    "background_color": "#00000000",
                    "is_bold": true,
                    "is_italic": false,
                    "outline_thickness": 2,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#227294FF",
                    "outline_blend_mode": "SrcOver",
                    "effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#FFFFFFFF",
                                "#B8FFF8FF",
                                "#66C7ECFF",
                                "#257CC3FF"
                            ],
                            "pos": [
                                0,
                                0.3,
                                0.65,
                                1
                            ]
                        }
                    },
                    "outline_effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0.5,
                                "y": 0
                            },
                            "end": {
                                "x": 0.5,
                                "y": 1
                            },
                            "colors": [
                                "#CDFBFFFF",
                                "#176082FF"
                            ],
                            "pos": [
                                0.0,
                                1.0
                            ]
                        }
                    },
                    "shadows": [],
                    "outline_shadows": [
                        {
                            "offsetx": 0,
                            "offsety": 0,
                            "blur_radius": 4,
                            "color": "#4BDFE48C",
                            "blend_mode": "SrcOver"
                        }
                    ]
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_arcade_duo{
            "arcade_duo", "街机双色", "Arcade Duo",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 48,
                    "color": "#F5F1FFFF",
                    "blend_mode": "SrcOver",
                    "background_color": "#00000000",
                    "is_bold": true,
                    "is_italic": true,
                    "outline_thickness": 1,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#231A42FF",
                    "outline_blend_mode": "SrcOver",
                    "effect": {
                        "effect_type": "none"
                    },
                    "outline_effect": {
                        "effect_type": "none"
                    },
                    "shadows": [
                        {
                            "offsetx": -3,
                            "offsety": 0,
                            "blur_radius": 0,
                            "color": "#FF438BFF",
                            "blend_mode": "SrcOver"
                        },
                        {
                            "offsetx": 3,
                            "offsety": 0,
                            "blur_radius": 0,
                            "color": "#30E2E7FF",
                            "blend_mode": "SrcOver"
                        }
                    ],
                    "outline_shadows": []
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_cyber_neon{
            "cyber_neon", "赛博霓虹", "Cyber Neon",
            R"FNT_PRESET(
            {
                "spacing": {
                    "auto_spacing": false,
                    "glyph_padding_xadvance": 14,
                    "auto_line_height": false,
                    "line_spacing": 0,
                    "glyph_padding_yadvance": 0,
                    "mapping_effect_scope": "per_character",
                    "mapping_text_spacing": 0
                },
                "text_style": {
                    "font_size": 40,
                    "color": "#FFFFFFFF",
                    "blend_mode": "SrcOver",
                    "background_color": "#CE626200",
                    "is_bold": false,
                    "is_italic": false,
                    "outline_thickness": 5,
                    "outline_thickness_render_scale": 2,
                    "outline_color": "#FFFFFFFF",
                    "outline_blend_mode": "SrcOver",
                    "effect": {
                        "effect_type": "none"
                    },
                    "outline_effect": {
                        "effect_type": "linear_gradient",
                        "linear_gradient": {
                            "begin": {
                                "x": 0,
                                "y": 1
                            },
                            "end": {
                                "x": 1,
                                "y": 1
                            },
                            "colors": [
                                "#741DE7FF",
                                "#E44D1FFF",
                                "#F21A14FF"
                            ],
                            "pos": []
                        }
                    },
                    "shadows": [],
                    "outline_shadows": [
                        {
                            "offsetx": 0,
                            "offsety": 0,
                            "blur_radius": 5,
                            "color": "#FF00FFFF",
                            "blend_mode": "SrcOver"
                        },
                        {
                            "offsetx": 0,
                            "offsety": 0,
                            "blur_radius": 10,
                            "color": "#FF00FFFF",
                            "blend_mode": "SrcOver"
                        },
                        {
                            "offsetx": 0,
                            "offsety": 0,
                            "blur_radius": 15,
                            "color": "#FF00FFFF",
                            "blend_mode": "SrcOver"
                        },
                        {
                            "offsetx": 0,
                            "offsety": 0,
                            "blur_radius": 5,
                            "color": "#FF00FFFF",
                            "blend_mode": "SrcOver"
                        },
                        {
                            "offsetx": 0,
                            "offsety": 0,
                            "blur_radius": 10,
                            "color": "#FF00FFFF",
                            "blend_mode": "SrcOver"
                        },
                        {
                            "offsetx": 0,
                            "offsety": 0,
                            "blur_radius": 15,
                            "color": "#FF00FFFF",
                            "blend_mode": "SrcOver"
                        },
                        {
                            "offsetx": 0,
                            "offsety": 0,
                            "blur_radius": 5,
                            "color": "#FF00FFFF",
                            "blend_mode": "SrcOver"
                        },
                        {
                            "offsetx": 0,
                            "offsety": 0,
                            "blur_radius": 10,
                            "color": "#FF00FFFF",
                            "blend_mode": "SrcOver"
                        },
                        {
                            "offsetx": 0,
                            "offsety": 0,
                            "blur_radius": 15,
                            "color": "#FF00FFFF",
                            "blend_mode": "SrcOver"
                        }
                    ]
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_shadow{
            "shadow", "阴影", "Shadow",
            R"FNT_PRESET(
            {
                "text_style": {
                    "font_size": 40,
                    "color": "#212121FF",
                    "shadows": [
                        {
                            "offsetx": 2,
                            "offsety": 3,
                            "blur_radius": 3,
                            "color": "#FF5722FE"
                        }
                    ],
                    "background_color": "",
                    "is_bold": false,
                    "is_italic": false,
                    "outline_thickness": 0,
                    "outline_thickness_render_scale": 1,
                    "outline_color": "#000000ff"
                }
            }
            )FNT_PRESET"
        };

        constexpr BuiltinPreset k_presets[] = {
            k_3d,
            k_silver_frost,
            k_retro_pixel,
            k_outer_glow,
            k_layered_glow,
            k_multi_stop_gradient,
            k_hollow_text,
            k_hollow_outline,
            k_sunset_orange,
            k_simple_outline,
            k_minimal_white,
            k_soft_cream,
            k_dreamy_amethyst,
            k_sea_salt_blue,
            k_gradient_outline,
            k_comic_burst,
            k_lava_flame,
            k_royal_gold,
            k_paper_silhouette,
            k_emerald_gem,
            k_english_display,
            k_strawberry_candy,
            k_mint_crystal,
            k_arcade_duo,
            k_cyber_neon,
            k_shadow,
        };
    }

    const std::vector<BuiltinPreset>& all()
    {
        static const std::vector<BuiltinPreset> presets(std::begin(k_presets), std::end(k_presets));
        return presets;
    }
}
