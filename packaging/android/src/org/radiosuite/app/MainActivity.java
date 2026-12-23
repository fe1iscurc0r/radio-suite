package org.radiosuite.app;

import android.hardware.display.DisplayManager;
import android.os.Bundle;
import android.util.Log;
import android.view.Display;
import android.view.WindowManager;
import org.qtproject.qt.android.bindings.QtActivity;

/**
 * K40 适配：面板支持 60/90/120Hz，MIUI 滚动时会临时切到 120Hz，而本 app
 * 渲染约 60fps——面板按 120Hz 扫描时会在窗口边缘（左挖孔黑条 + 顶状态栏）
 * 呈现撕裂，用户描述为「刷新率不同步」。这里把面板钉在 60Hz 档位。
 * 失败只是回退到系统自动切档，不影响功能。
 */
public class MainActivity extends QtActivity {
    private static final String TAG = "radio-suite";

    @Override
    public void onCreate(Bundle savedInstanceState) {
        try {
            DisplayManager dm = (DisplayManager) getSystemService(DISPLAY_SERVICE);
            Display d = dm.getDisplay(Display.DEFAULT_DISPLAY);
            Display.Mode cur = d.getMode();
            for (Display.Mode m : d.getSupportedModes()) {
                if (Math.round(m.getRefreshRate()) == 60
                        && m.getPhysicalWidth() == cur.getPhysicalWidth()
                        && m.getPhysicalHeight() == cur.getPhysicalHeight()) {
                    WindowManager.LayoutParams lp = getWindow().getAttributes();
                    lp.preferredDisplayModeId = m.getModeId();
                    // preferredRefreshRate 作为兜底提示（部分 ROM 只认这个）
                    lp.preferredRefreshRate = 60.0f;
                    getWindow().setAttributes(lp);
                    Log.i(TAG, "display pinned to " + m.getModeId()
                            + " @" + m.getRefreshRate() + "Hz");
                    break;
                }
            }
        } catch (Exception e) {
            Log.w(TAG, "pin 60Hz failed", e);
        }
        super.onCreate(savedInstanceState);
    }
}
