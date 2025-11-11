// 防水屏幕外壳设计 - 修正版（凹槽式背板+屏幕卡扣）
// 屏幕尺寸：106 x 68 x 8.8mm

// 基本参数
screen_length = 106;
screen_width = 68;
screen_height = 8.8;

// 外壳扩展尺寸
extension_right = 5;
extension_bottom = 22;
extension_depth = 35;

// 外壳厚度
wall_thickness = 3;

// 按钮参数
button_diameter = 12;
button_positions = [15, 35, 95]; // 距左侧距离
button_center_from_bottom = 11;

// 屏幕边缘留白
screen_margin = 4;

// 屏幕插入式参数
screen_insert_depth = 0;   // 屏幕插入深度（比屏幕厚度深一些）
screen_tolerance = 0.2;    // 屏幕插入公差

// M2螺丝参数
m2_hole_diameter = 2;
m2_thread_diameter = 1.6; // M2螺纹内径
m2_hex_diameter = 4.5; // M2六角铜柱直径
m2_hex_height = 3;

// 凹槽式背板参数
groove_depth = 3;         // 背板凹槽深度
groove_clearance = 0.2;   // 背板插入间隙
cable_opening_size = 13;  // 电线开窗尺寸（正方形边长）

// 计算总体尺寸
case_length = screen_length + extension_right + 2 * wall_thickness;
case_width = screen_width + extension_bottom + 2 * wall_thickness;
case_height = screen_height + extension_depth + wall_thickness;

echo("外壳总尺寸:", case_length, "x", case_width, "x", case_height);

// 主模块选择
part = "all"; // 可选: "main", "back_panel", "connector", "all"

if (part == "all" || part == "main") {
    translate([0, 0, 0]) main_case();
}

if (part == "all" || part == "back_panel") {
    translate([case_length + 10, 0, 0]) back_panel();
}

if (part == "all" || part == "connector") {
    translate([0, case_width + 10, 0]) {
        for (i = [0:3]) {
            translate([i * 15, 0, 0]) m2_connector();
        }
    }
}

// 主外壳模块（正面塞入式屏幕，无卡扣）
// 主外壳模块（修正版）
module main_case() {
    difference() {
        // 外壳主体
        cube([case_length, case_width, case_height]);

        // ---------------- 内部空腔 ----------------
        // 内腔从前壁厚度开始，留出前后两侧各 wall_thickness 的壳体
        translate([wall_thickness, wall_thickness, wall_thickness]) {
            cube([
                case_length - 2 * wall_thickness,
                case_width  - 2 * wall_thickness,
                case_height - 2 * wall_thickness  // 保留前后厚度
            ]);
        }

        // ==== 正面屏幕显示窗口（只切穿前壁的显示区域） ====
        translate([wall_thickness + screen_margin,
                   wall_thickness + screen_margin,
                   -0.1]) {
            cube([
                screen_length - 2 * screen_margin,
                screen_width  - 2 * screen_margin,
                wall_thickness + 0.2   // 仅穿透前壁
            ]);
        }

        // ==== 屏幕完整长方体腔体（从 z=0 开始，包含前表面） ====
        // 说明：屏幕前表面与外壳外表面齐平时，screen_insert_depth = 0。
        translate([wall_thickness - screen_tolerance,
                   wall_thickness - screen_tolerance,
                   0]) { // 从外壳最前端（z=0）开始挖
            cube([
                screen_length + 2 * screen_tolerance,
                screen_width  + 2 * screen_tolerance,
                screen_height + screen_insert_depth
            ]);
        }

        // ==== 右侧元件/排线空间（屏幕后方预留，位于内部腔体内） ====
        // 放在屏幕后侧、靠右的位置：从内部腔体高度起点 wall_thickness 开始
        translate([wall_thickness + screen_length - extension_right,
                   wall_thickness + 10,
                   wall_thickness]) {
            cube([
                extension_right + 2,           // x 长度（可微调）
                screen_width - 20,             // y 长度（保持原设计）
                extension_depth                // z 高度（深度，位于内部腔体内）
            ]);
        }

        // ==== 按钮孔位 ====
        for (x_pos = button_positions) {
            translate([wall_thickness + x_pos,
                       case_width - wall_thickness - button_center_from_bottom,
                       -0.1]) {
                cylinder(h = wall_thickness + 0.2,
                         d = button_diameter,
                         $fn = 20);
            }
        }

        // ==== M2 铜柱安装孔（屏幕四角） ====
        connector_depth = extension_depth + wall_thickness + groove_depth;
        for (i = [0:1]) {
            for (j = [0:1]) {
                translate([
                    wall_thickness + screen_margin + i * (screen_length - 2 * screen_margin),
                    wall_thickness + screen_margin + j * (screen_width  - 2 * screen_margin),
                    screen_height
                ]) {
                    cylinder(h = connector_depth,
                             d = m2_hex_diameter + 0.3,
                             $fn = 6);
                }
            }
        }

        // ==== 背面板凹槽式插槽 ====
        translate([wall_thickness - groove_clearance,
                   wall_thickness - groove_clearance,
                   case_height - wall_thickness - groove_depth]) {
            cube([
                case_length - 2 * wall_thickness + 2 * groove_clearance,
                case_width  - 2 * wall_thickness + 2 * groove_clearance,
                groove_depth + wall_thickness + 0.1
            ]);
        }
    }
}




// 背面板 - 凹槽式设计（从后面塞入）
module back_panel() {
    difference() {
        union() {
            // 主体面板
            cube([case_length - 2 * wall_thickness, 
                  case_width - 2 * wall_thickness, 
                  wall_thickness]);
            
            // 四边插入凸边（比凹槽小一点，便于插入）
            insert_thickness = groove_depth - groove_clearance;
            
            // 底边插入凸边
            translate([0, 
                       case_width - 2*wall_thickness - insert_thickness, 
                       wall_thickness]) {
                cube([case_length - 2*wall_thickness, 
                      insert_thickness, 
                      insert_thickness]);
            }
            
            // 上边插入凸边
            translate([0, 
                       0, 
                       wall_thickness]) {
                cube([case_length - 2*wall_thickness, 
                      insert_thickness, 
                      insert_thickness]);
            }
            
            // 左边插入凸边
            translate([0, 
                       0, 
                       wall_thickness]) {
                cube([insert_thickness, 
                      case_width - 2*wall_thickness, 
                      insert_thickness]);
            }
            
            // 右边插入凸边
            translate([case_length - 2*wall_thickness - insert_thickness, 
                       0, 
                       wall_thickness]) {
                cube([insert_thickness, 
                      case_width - 2*wall_thickness, 
                      insert_thickness]);
            }
        }
        
        // 中心电线开窗（50mm正方形）
        center_x = (case_length - 2 * wall_thickness - cable_opening_size) / 2;
        center_y = (case_width - 2 * wall_thickness - cable_opening_size) / 2;
        translate([center_x, 
                   center_y, 
                   -0.1]) {
            cube([cable_opening_size, 
                  cable_opening_size, 
                  wall_thickness + 0.2]);
        }
        
        // M2螺丝孔 - 对应铜柱连接件的位置
        for (i = [0:1]) {
            for (j = [0:1]) {
                translate([screen_margin + i * (screen_length - 2 * screen_margin), 
                           screen_margin + j * (screen_width - 2 * screen_margin), 
                           -0.1]) {
                    // 螺丝通孔
                    cylinder(h = wall_thickness + groove_depth + 0.2, 
                            d = m2_hole_diameter, 
                            $fn = 10);
                    // 螺丝头沉孔
                    translate([0, 0, wall_thickness + groove_depth - 2]) {
                        cylinder(h = 3, 
                                d = 4, 
                                $fn = 10);
                    }
                }
            }
        }
    }
}

// M2一体式铜柱连接件
module m2_connector() {
    total_length = extension_depth + wall_thickness + groove_depth;
    thread_length = 4; // 螺柱长度（按要求改为4mm）
    
    difference() {
        union() {
            // 主体六角柱
            cylinder(h = total_length - thread_length, d = m2_hex_diameter, $fn = 6);
            
            // 螺柱部分（底部，4mm长）
            translate([0, 0, -thread_length]) {
                cylinder(h = thread_length, d = m2_thread_diameter, $fn = 10);
            }
        }
        
        // 顶部螺孔（连接屏幕）
        translate([0, 0, total_length - thread_length - 6]) {
            cylinder(h = 8, d = m2_thread_diameter, $fn = 10);
            // 螺纹简化表示
            for(i = [0:15]) {
                translate([0, 0, i * 0.4]) {
                    cylinder(h = 0.2, d = m2_thread_diameter + 0.2, $fn = 10);
                }
            }
        }
    }
    
    echo("铜柱连接件总长度:", total_length, "螺柱长度:", thread_length);
}