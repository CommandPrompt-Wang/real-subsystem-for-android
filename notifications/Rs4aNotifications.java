// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang
import android.app.*;
import android.content.*;
import android.content.pm.*;
import android.os.*;
import android.service.notification.StatusBarNotification;
import org.json.*;
import java.io.*;
import java.lang.reflect.*;
import java.nio.charset.StandardCharsets;

public final class Rs4aNotifications {
    private static Context context() throws Exception {
        Class<?> thread=Class.forName("android.app.ActivityThread");
        Object instance=thread.getMethod("systemMain").invoke(null);
        return (Context)thread.getMethod("getSystemContext").invoke(instance);
    }
    private static Object manager() throws Exception {
        Object binder=Class.forName("android.os.ServiceManager").getMethod("getService",String.class).invoke(null,"notification");
        Object manager=Class.forName("android.app.INotificationManager$Stub").getMethod("asInterface",IBinder.class).invoke(null,binder);
        return manager;
    }
    private static StatusBarNotification[] active() throws Exception {
        Method get=Class.forName("android.app.INotificationManager").getMethod("getActiveNotifications",String.class);
        Object result=get.invoke(manager(),android.os.Process.myUid()==0?"android":"com.android.shell");
        if(result==null)throw new SecurityException("Active notification objects unavailable");
        return (StatusBarNotification[])result;
    }
    private static String text(CharSequence s){return s==null?"":s.toString();}
    static String body(Notification n) {
        Bundle e=n.extras;
        if(e==null)return text(n.tickerText);
        Parcelable[] messages=e.getParcelableArray("android.messages");
        if(messages!=null&&messages.length>0){
            StringBuilder out=new StringBuilder();
            for(Parcelable p:messages){
                if(!(p instanceof Bundle))continue;
                Bundle m=(Bundle)p;
                String message=text(m.getCharSequence("text"));
                if(message.isEmpty())continue;
                String sender=text(m.getCharSequence("sender"));
                if(Build.VERSION.SDK_INT>=28){
                    Person person=m.getParcelable("sender_person");
                    if(person!=null)sender=text(person.getName());
                }
                if(out.length()>0)out.append('\n');
                if(!sender.isEmpty())out.append(sender).append(": ");
                out.append(message);
            }
            if(out.length()>0)return out.toString();
        }
        String big=text(e.getCharSequence(Notification.EXTRA_BIG_TEXT));
        if(!big.isEmpty())return big;
        CharSequence[] lines=e.getCharSequenceArray(Notification.EXTRA_TEXT_LINES);
        if(lines!=null&&lines.length>0){StringBuilder out=new StringBuilder();for(CharSequence line:lines){if(line==null)continue;if(out.length()>0)out.append('\n');out.append(line);}if(out.length()>0)return out.toString();}
        String plain=text(e.getCharSequence(Notification.EXTRA_TEXT));
        return plain.isEmpty()?text(n.tickerText):plain;
    }
    private static String label(Context c,String pkg){
        try {PackageManager pm=c.getPackageManager();return text(pm.getApplicationLabel(pm.getApplicationInfo(pkg,0)));}
        catch(Exception ignored){return pkg;}
    }
    private static JSONObject failure(String kind,String detail)throws Exception{return new JSONObject().put("ok",false).put("kind",kind).put("error",detail);}
    public static void main(String[] args) {
        JSONObject result;
        boolean sending=false;
        try {
            String line=new BufferedReader(new InputStreamReader(System.in,StandardCharsets.UTF_8)).readLine();
            JSONObject request=new JSONObject(line);
            Context c=context();String op=request.getString("op");
            if(op.equals("labels")){
                JSONObject labels=new JSONObject();JSONArray packages=request.getJSONArray("packages");
                for(int i=0;i<packages.length();i++){String pkg=packages.getString(i);labels.put(pkg,label(c,pkg));}
                result=new JSONObject().put("ok",true).put("labels",labels);
            }else {
                StatusBarNotification[] notifications=active();
                if(op.equals("snapshot")){
                    JSONArray list=new JSONArray();
                    for(StatusBarNotification sbn:notifications){
                        Notification n=sbn.getNotification();
                        if((n.flags&(Notification.FLAG_ONGOING_EVENT|Notification.FLAG_FOREGROUND_SERVICE|Notification.FLAG_GROUP_SUMMARY))!=0||sbn.getPackageName().equals("android"))continue;
                        list.put(new JSONObject().put("key",sbn.getKey()).put("package",sbn.getPackageName())
                            .put("source",label(c,sbn.getPackageName())).put("title",n.extras==null?"":text(n.extras.getCharSequence(Notification.EXTRA_TITLE)))
                            .put("text",body(n)).put("clickable",n.contentIntent!=null));
                    }
                    result=new JSONObject().put("ok",true).put("notifications",list);
                }else if(op.equals("click")||op.equals("prepareClick")){
                    String key=request.getString("key");StatusBarNotification found=null;
                    for(StatusBarNotification sbn:notifications)if(sbn.getKey().equals(key)){found=sbn;break;}
                    if(found==null)result=failure("gone","Notification no longer exists");
                    else if(found.getNotification().contentIntent==null)result=failure("unavailable","Notification has no content intent");
                    else if(op.equals("prepareClick")){
                        String target=found.getPackageName();
                        PendingIntent action=found.getNotification().contentIntent;
                        try{
                            boolean activity=(Boolean)PendingIntent.class.getMethod("isActivity").invoke(action);
                            if(activity){
                                Intent intent=(Intent)PendingIntent.class.getMethod("getIntent").invoke(action);
                                ComponentName component=intent.resolveActivity(c.getPackageManager());
                                if(component!=null)target=component.getPackageName();
                            }
                        }catch(ReflectiveOperationException ignored){}
                        result=new JSONObject().put("ok",true).put("package",target).put("source",label(c,target));
                    }else{
                        ActivityOptions options=ActivityOptions.makeBasic();
                        options.setLaunchDisplayId(request.optInt("display",0));
                        if(Build.VERSION.SDK_INT>=34){
                            // Explicitly allow the user-requested notification activation.
                            ActivityOptions.class.getMethod("setPendingIntentBackgroundActivityStartMode",int.class).invoke(options,1);
                        }
                        sending=true;
                        found.getNotification().contentIntent.send(c,0,null,null,null,null,options.toBundle());
                        result=new JSONObject().put("ok",true).put("package",found.getPackageName());
                        if((found.getNotification().flags&Notification.FLAG_AUTO_CANCEL)!=0){
                            try{
                                Class<?> api=Class.forName("android.app.INotificationManager");
                                Method cancel;
                                try{cancel=api.getMethod("cancelNotificationWithTag",String.class,String.class,int.class,int.class);
                                    cancel.invoke(manager(),found.getPackageName(),found.getTag(),found.getId(),((Integer)UserHandle.class.getMethod("getIdentifier").invoke(found.getUser())).intValue());}
                                catch(NoSuchMethodException modern){
                                    cancel=api.getMethod("cancelNotificationWithTag",String.class,String.class,String.class,int.class,int.class);
                                    cancel.invoke(manager(),found.getPackageName(),found.getPackageName(),found.getTag(),found.getId(),((Integer)UserHandle.class.getMethod("getIdentifier").invoke(found.getUser())).intValue());
                                }
                            }catch(Exception cancelFailure){result.put("warning","Notification opened; automatic dismissal failed");}
                        }
                    }
                }else result=failure("unavailable","Unknown operation");
            }
        }catch(Throwable e){
            while(e instanceof InvocationTargetException&&e.getCause()!=null)e=e.getCause();
            try{result=failure(sending?"unknown":e instanceof SecurityException?"permission":"unavailable",e.toString());}
            catch(Exception impossible){throw new RuntimeException(impossible);}
        }
        System.out.println(result.toString());System.out.flush();System.exit(0);
    }
}
