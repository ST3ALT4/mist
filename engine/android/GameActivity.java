package mist.engine;

import android.content.pm.ApplicationInfo;

import org.libsdl.app.SDLActivity;

public class GameActivity extends SDLActivity {
    // The development options that `mist run --android -- ...` sends. Any app may start
    // this activity, so builds for players do not listen.
    @Override
    protected String[] getArguments() {
        boolean debuggable = (getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0;
        String[] args = debuggable ? getIntent().getStringArrayExtra("args") : null;
        return args != null ? args : new String[0];
    }

    // Android keeps the process of a closed app around. End it, so that the next start
    // does not find global variables as the last run left them.
    @Override
    protected void onDestroy() {
        boolean closing = isFinishing();
        super.onDestroy();
        if (closing) System.exit(0);
    }
}
