// SPDX-License-Identifier: Apache-2.0
import android.app.*;
import android.content.*;
import android.os.*;
import java.lang.reflect.*;
public class NotificationProbe {
 public static void main(String[] args)throws Exception{
  Class<?> at=Class.forName("android.app.ActivityThread");Object t=at.getMethod("systemMain").invoke(null);
  Context c=((Context)at.getMethod("getSystemContext").invoke(t)).createPackageContext("com.android.shell",0);
  IBinder binder=(IBinder)Class.forName("android.os.ServiceManager").getMethod("getService",String.class).invoke(null,"notification");
  Class<?> api=Class.forName("android.app.INotificationManager");Object manager=Class.forName("android.app.INotificationManager$Stub").getMethod("asInterface",IBinder.class).invoke(null,binder);
  if(args[0].equals("cancel")){
   api.getMethod("cancelNotificationWithTag",String.class,String.class,int.class,int.class).invoke(manager,"com.android.shell","rs4a-notification-probe",2020,0);
  }else{
   Notification.Builder b=new Notification.Builder(c,"shell_cmd").setSmallIcon(android.R.drawable.ic_dialog_info).setContentTitle("RSA-rich-probe").setContentText("short fallback");
   if(args[0].equals("bigtext"))b.setStyle(new Notification.BigTextStyle().bigText("Long first line\n第二行 🙂 (parentheses)\nLast line"));
   if(args[0].equals("inbox"))b.setStyle(new Notification.InboxStyle().addLine("Line one").addLine("第二条"));
   if(args[0].equals("messaging"))b.setStyle(new Notification.MessagingStyle(new Person.Builder().setName("Me").build()).setConversationTitle("RSA-chat").addMessage("Hello",1,new Person.Builder().setName("Alice").build()).addMessage("你好🙂",2,new Person.Builder().setName("Bob").build()));
   if(args[0].equals("click"))b.setAutoCancel(true).setContentIntent(PendingIntent.getActivity(c,2020,new Intent("android.settings.SETTINGS").addFlags(Intent.FLAG_ACTIVITY_NEW_TASK),PendingIntent.FLAG_UPDATE_CURRENT|PendingIntent.FLAG_IMMUTABLE));
   api.getMethod("enqueueNotificationWithTag",String.class,String.class,String.class,int.class,Notification.class,int.class).invoke(manager,"com.android.shell","com.android.shell","rs4a-notification-probe",2020,b.build(),0);
  }
  System.out.println("PROBE_OK");System.exit(0);
 }
}
